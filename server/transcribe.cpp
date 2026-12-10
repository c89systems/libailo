/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo_speech_text_internal.hpp"
#include "server.hpp"
#include "transcript.hpp"

#include <cerrno>
#include <csignal>
#include <exception>
#include <fcntl.h>
#include <getopt.h>
#include <pslog.h>
#include <stdexcept>
#include <sys/stat.h>
#include <system_error>
#include <unistd.h>

namespace ailo::server {
namespace {
constexpr char usage[] =
    "Usage: ailo transcribe [--mic | --mix | FILE] [options]\n"
    "Alias: ailo tx\n\n"
    "  --mic                     Default PipeWire microphone\n"
    "  --mix                     Default PipeWire playback monitor\n"
    "  FILE                      WAV, MP3 or FLAC audio\n"
    "  -o, --output FILE         Write to FILE (- for stdout, the default)\n"
    "  --format json|srt|text    Output format (default json)\n"
    "  --model GGUF              Override the default Parakeet recognizer\n"
    "  --language LOCALE|auto   Language override for a multilingual model\n"
    "  --vad-model GGUF          Override the silence detector\n"
    "  --diarization-model GGUF  Override the speaker diarizer\n"
    "  --no-diarization          Disable speaker labels\n"
    "  --punctuation DIRECTORY   Use punctuation.mnn and vocab.gguf\n"
    "  --offline                 Use cached or local models\n"
    "  --log-level LEVEL         trace, debug, info (default), warn, error\n"
    "  --help                    Show this help\n\n"
    "Without an input, transcribe the microphone. Ctrl+C finishes capture.\n";

volatile std::sig_atomic_t stopping = 0;
void stop(int) { stopping = 1; }
int progress(void *, unsigned, unsigned, ailo_u64, ailo_u64) {
  return !stopping;
}

struct options {
  ailo_speech_receiver_config config = ailo_speech_receiver_default_config();
  ailo_artifact_source recognizer{}, vad{}, diarizer{}, punctuation{}, vocab{};
  std::string punctuation_path, vocab_path;
  transcript_format format = transcript_format::json;
  pslog_level log_level = PSLOG_LEVEL_INFO;
  const char *input = nullptr;
  const char *output = "-";
  bool help = false;
};

bool parse(int argc, char **argv, options &out) {
  const option flags[] = {
      {"mic", no_argument, nullptr, 'm'},
      {"mix", no_argument, nullptr, 'x'},
      {"output", required_argument, nullptr, 'o'},
      {"format", required_argument, nullptr, 'f'},
      {"model", required_argument, nullptr, 'r'},
      {"language", required_argument, nullptr, 'l'},
      {"vad-model", required_argument, nullptr, 'v'},
      {"diarization-model", required_argument, nullptr, 'd'},
      {"no-diarization", no_argument, nullptr, 'n'},
      {"punctuation", required_argument, nullptr, 'p'},
      {"offline", no_argument, nullptr, 'c'},
      {"log-level", required_argument, nullptr, 'g'},
      {"help", no_argument, nullptr, 'h'},
      {nullptr, 0, nullptr, 0}};
  out.config.enable_diarization = 1;
  opterr = 0;
  optind = 2;
  for (int flag;
       (flag = getopt_long(argc, argv, "o:h", flags, nullptr)) != -1;) {
    const std::string_view value = optarg ? optarg : "";
    if (optarg && (value.empty() || value.substr(0, 2) == "--"))
      return false;
    switch (flag) {
    case 'm':
    case 'x':
      if (out.config.input != AILO_SPEECH_INPUT_PCM)
        return false;
      out.config.input = flag == 'm' ? AILO_SPEECH_INPUT_MICROPHONE
                                     : AILO_SPEECH_INPUT_PLAYBACK;
      break;
    case 'o':
      out.output = optarg;
      break;
    case 'r':
      out.recognizer.local_path = optarg;
      break;
    case 'v':
      out.vad.local_path = optarg;
      break;
    case 'd':
      out.diarizer.local_path = optarg;
      break;
    case 'l':
      out.config.language = optarg;
      break;
    case 'p':
      out.punctuation_path = std::string(value) + "/punctuation.mnn";
      out.vocab_path = std::string(value) + "/vocab.gguf";
      break;
    case 'n':
      out.config.enable_diarization = 0;
      break;
    case 'c':
      out.config.offline = 1;
      break;
    case 'h':
      out.help = true;
      break;
    case 'f':
      if (value == "json")
        out.format = transcript_format::json;
      else if (value == "srt")
        out.format = transcript_format::srt;
      else if (value == "text")
        out.format = transcript_format::text;
      else
        return false;
      break;
    case 'g':
      if (value == "trace")
        out.log_level = PSLOG_LEVEL_TRACE;
      else if (value == "debug")
        out.log_level = PSLOG_LEVEL_DEBUG;
      else if (value == "info")
        out.log_level = PSLOG_LEVEL_INFO;
      else if (value == "warn")
        out.log_level = PSLOG_LEVEL_WARN;
      else if (value == "error")
        out.log_level = PSLOG_LEVEL_ERROR;
      else
        return false;
      break;
    default:
      return false;
    }
  }
  if (optind < argc) {
    if (optind + 1 != argc || !*argv[optind] ||
        out.config.input != AILO_SPEECH_INPUT_PCM)
      return false;
    out.input = argv[optind];
  } else if (out.config.input == AILO_SPEECH_INPUT_PCM)
    out.config.input = AILO_SPEECH_INPUT_MICROPHONE;
  if (!out.config.enable_diarization && out.diarizer.local_path)
    return false;
  out.config.recognizer = &out.recognizer;
  out.config.vad = &out.vad;
  out.config.diarization = &out.diarizer;
  out.config.progress = progress;
  if (!out.punctuation_path.empty()) {
    out.punctuation.local_path = out.punctuation_path.c_str();
    out.vocab.local_path = out.vocab_path.c_str();
    out.config.enable_punctuation = 1;
    out.config.punctuation_model = &out.punctuation;
    out.config.punctuation_vocabulary = &out.vocab;
  }
  return true;
}

using file_ptr = std::unique_ptr<FILE, decltype(&std::fclose)>;
[[noreturn]] void io_error(const char *action) {
  throw std::system_error(errno, std::generic_category(), action);
}

file_ptr open_output(const options &opt) {
  const bool to_stdout = std::string_view(opt.output) == "-";
  const int fd = to_stdout
                     ? fcntl(STDOUT_FILENO, F_DUPFD_CLOEXEC, 0)
                     : open(opt.output, O_WRONLY | O_CLOEXEC | O_CREAT, 0666);
  if (fd < 0)
    io_error("Cannot open transcript output");
  struct descriptor {
    int fd;
    ~descriptor() {
      if (fd >= 0)
        close(fd);
    }
  } owned{fd};
  if (!to_stdout) {
    struct stat dest{};
    if (fstat(fd, &dest) < 0)
      io_error("Cannot inspect transcript output");
    for (const char *path :
         {opt.input, opt.recognizer.local_path, opt.vad.local_path,
          opt.diarizer.local_path, opt.punctuation.local_path,
          opt.vocab.local_path}) {
      struct stat input{};
      if (path && stat(path, &input) == 0 && dest.st_dev == input.st_dev &&
          dest.st_ino == input.st_ino)
        throw std::invalid_argument("Transcript output is also an input file");
    }
    if (S_ISREG(dest.st_mode) && ftruncate(fd, 0) < 0)
      io_error("Cannot truncate transcript output");
  }
  file_ptr file(fdopen(fd, "w"), std::fclose);
  if (!file)
    io_error("Cannot open transcript stream");
  owned.fd = -1;
  // Some native engines print diagnostics through stdout. Isolate that
  // channel before model initialization, including with -o FILE.
  if (dup2(STDERR_FILENO, STDOUT_FILENO) < 0)
    io_error("Cannot isolate transcript output from native diagnostics");
  return file;
}

struct delivery {
  transcript *output = nullptr;
  std::exception_ptr failure;

  static int receive(void *user, const ailo_speech_fragment *event) noexcept {
    auto &self = *static_cast<delivery *>(user);
    try {
      self.output->append(*event);
      return 1;
    } catch (...) {
      self.failure = std::current_exception();
      return -1;
    }
  }
};

int run(const options &opt, pslog_logger *log) {
  if (!cpu_supported()) {
    pslog_error(log,
                "Transcription requires SSE4.2, AVX, AVX2, BMI2, FMA and F16C",
                nullptr, 0);
    return 2;
  }
  struct sigaction action{};
  action.sa_handler = stop;
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGINT, &action, nullptr) ||
      sigaction(SIGTERM, &action, nullptr))
    io_error("Cannot install transcription shutdown handler");
  action.sa_handler = SIG_IGN;
  if (sigaction(SIGPIPE, &action, nullptr))
    io_error("Cannot install transcript output handler");

  if (opt.input) {
    struct stat input{};
    if (stat(opt.input, &input) != 0)
      io_error("Cannot inspect input audio file");
    if (!S_ISREG(input.st_mode))
      throw std::invalid_argument("Audio input must be a regular file");
  }
  auto file = open_output(opt);
  transcript output(file.get(), opt.format, opt.config.enable_diarization != 0);
  delivery sink{&output, {}};
  const auto source = opt.input ? opt.input
                      : opt.config.input == AILO_SPEECH_INPUT_PLAYBACK
                          ? "PipeWire mix"
                          : "PipeWire microphone";
  const pslog_field fields[] = {
      pslog_str("input", source),
      pslog_bool("diarization", opt.config.enable_diarization)};
  pslog_info(log, "Starting transcription", fields, 1);
  pslog_debug(log, "Opening speech receiver", fields, 2);
  ailo_error error{};
  ailo_speech_receiver *raw = nullptr;
  auto status = ailo_speech_receiver_new_timed(&opt.config, delivery::receive,
                                               &sink, &raw, &error);
  const std::unique_ptr<ailo_speech_receiver,
                        decltype(&ailo_speech_receiver_destroy)>
      receiver(raw, ailo_speech_receiver_destroy);
  if (status == AILO_OK) {
    pslog_trace(log, "Speech receiver opened", nullptr, 0);
    if (opt.input)
      status = client::decode_audio_file(
          opt.input,
          [&](const float *pcm, size_t count) {
            return stopping ? AILO_CANCELLED
                            : receiver->push(raw, pcm, count, &error);
          },
          &error);
    else
      while (status == AILO_OK && !stopping)
        status = receiver->poll(raw, 50, &error);
    if (status == AILO_OK || (status == AILO_CANCELLED && stopping))
      status = receiver->finish(raw, &error);
  }
  if (sink.failure)
    std::rethrow_exception(sink.failure);
  output.finish();
  if (std::fclose(file.release()) != 0)
    io_error("Cannot close transcript output");
  if (status == AILO_CANCELLED && stopping) {
    pslog_warn(log, "Stopped before the speech receiver opened", nullptr, 0);
    return 130;
  }
  if (status != AILO_OK) {
    const auto diagnostic = pslog_str("detail", error.message);
    pslog_error(log, "Transcription failed", &diagnostic, 1);
    return 1;
  }
  pslog_info(log, "Transcription complete", nullptr, 0);
  return 0;
}
} // namespace

int transcribe_command(int argc, char **argv) {
  pslog_config logging;
  pslog_default_config(&logging);
  logging.output = pslog_output_from_fp(stderr, 0);
  const auto destroy = [](pslog_logger *p) { p->destroy(p); };
  std::unique_ptr<pslog_logger, decltype(destroy)> log(nullptr, destroy);
  try {
    options opt;
    const bool valid = parse(argc, argv, opt);
    if (valid && opt.help) {
      std::fputs(usage, stdout);
      return 0;
    }
    logging.min_level = opt.log_level;
    log.reset(pslog_new(&logging));
    if (!log) {
      std::fputs("ailo transcribe: cannot initialize logging\n", stderr);
      return 1;
    }
    if (!valid) {
      pslog_error(log.get(), "Invalid transcription arguments", nullptr, 0);
      std::fputs(usage, stderr);
      return 2;
    }
    return run(opt, log.get());
  } catch (const std::exception &error) {
    if (log) {
      const auto detail = pslog_str("detail", error.what());
      pslog_error(log.get(), "Transcription failed", &detail, 1);
    } else
      std::fprintf(stderr, "ailo transcribe: %s\n", error.what());
    return 1;
  }
}
} // namespace ailo::server
