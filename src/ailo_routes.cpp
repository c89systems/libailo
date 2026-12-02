/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/routes.h"
#include "ailo_error_internal.h"
#include "ailo_roboflow_routes.hpp"

#include <cstring>
#include <string_view>

#define AILO_PUBLIC extern "C" __attribute__((visibility("default")))

AILO_PUBLIC ailo_route ailo_route_for_target(const char *target) {
  constexpr size_t limit = 16384;
  if (!target)
    return AILO_ROUTE_UNMATCHED;
  const auto size = strnlen(target, limit + 1);
  const std::string_view origin(target, size);
  if (size > limit || origin.empty() || origin.front() != '/' ||
      origin.find_first_of("# \t\r\n") != std::string_view::npos)
    return AILO_ROUTE_UNMATCHED;
  const auto path = origin.substr(0, origin.find('?'));
  if (path == AILO_TTS_HTTP_PATH)
    return AILO_ROUTE_SPEECH;
  if (path == AILO_SPEAK_WS_PATH)
    return AILO_ROUTE_SPEAK;
  if (path == AILO_LISTEN_WS_PATH)
    return AILO_ROUTE_LISTEN;
  const auto slash = path.find('/', 1);
  const auto version =
      path.substr(1, slash == std::string_view::npos ? slash : slash - 1);
  // Match just the raw first segment. An encoded slash is part of a segment.
  if (version == "v1" || version == "%761" || version == "v%31" ||
      version == "%76%31")
    return AILO_ROUTE_OPENAI;
  for (const auto &route : ailo::roboflow::routes)
    if (path == route.path)
      return AILO_ROUTE_ROBOFLOW;
  if (slash != std::string_view::npos && slash > 1 && slash + 1 < path.size() &&
      path.find('/', slash + 1) == std::string_view::npos)
    return AILO_ROUTE_ROBOFLOW;
  return AILO_ROUTE_UNMATCHED;
}

AILO_PUBLIC ailo_status ailo_routes_handle(const ailo_routes *routes,
                                           const ailo_http_request *request,
                                           const ailo_http_transport *transport,
                                           ailo_handler_info *info,
                                           ailo_error *error) {
  ailo_error_clear(error);
  if (info)
    *info = {};
  if (!routes || !request || !request->target || !transport ||
      !transport->begin || !transport->write || !transport->finish ||
      !transport->abort)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Invalid HTTP dispatch arguments");
  switch (ailo_route_for_target(request->target)) {
  case AILO_ROUTE_OPENAI:
    if (routes->openai)
      return ailo_handler_handle(routes->openai, request, transport, info,
                                 error);
    break;
  case AILO_ROUTE_SPEECH:
    if (routes->speech)
      return ailo_tts_http_handler_handle(routes->speech, request, transport,
                                          info, error);
    break;
  case AILO_ROUTE_ROBOFLOW:
    if (routes->roboflow) {
      ailo_roboflow_info result{};
      const auto status = ailo_roboflow_handler_handle(
          routes->roboflow, request, transport, &result, error);
      if (info) {
        info->http_status = result.http_status;
        info->started = result.started;
        info->completed = result.completed;
        info->aborted = result.aborted;
        info->bytes_written = result.bytes_written;
        std::memcpy(info->request_id, result.request_id,
                    sizeof(result.request_id));
      }
      return status;
    }
    break;
  default:
    break;
  }
  return ailo_error_set(error, AILO_NOT_FOUND, "HTTP route is unclaimed");
}

AILO_PUBLIC ailo_status
ailo_routes_audio_open(const ailo_routes *routes, const char *target,
                       const ailo_audio_ws_transport *transport,
                       ailo_audio_ws **session, ailo_error *error) {
  ailo_error_clear(error);
  if (session)
    *session = nullptr;
  if (!routes || !target || !transport || !transport->send ||
      !transport->close || !session)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Invalid WebSocket dispatch arguments");
  const auto route = ailo_route_for_target(target);
  if (route == AILO_ROUTE_SPEAK && routes->speak)
    return ailo_speak_ws_new(routes->speak, transport, session, error);
  if (route == AILO_ROUTE_LISTEN && routes->listen)
    return ailo_listen_ws_new(routes->listen, transport, session, error);
  return ailo_error_set(error, AILO_NOT_FOUND, "WebSocket route is unclaimed");
}
