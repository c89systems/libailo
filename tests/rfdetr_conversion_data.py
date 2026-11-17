"""Generate small converter metadata inputs; CTest/native code judge results."""
import importlib.util
from pathlib import Path
import sys
from types import SimpleNamespace

sys.dont_write_bytecode = True
spec = importlib.util.spec_from_file_location(
    "converter", Path(__file__).resolve().parents[1] /
    "vendor/rfdetr/scripts/convert_rfdetr_to_gguf.py")
converter = importlib.util.module_from_spec(spec)
spec.loader.exec_module(converter)
root = Path(sys.argv[1])
root.mkdir(parents=True, exist_ok=True)
cases = {
    "custom": (3, {"args": {"class_names": ["cat", "猫"]}}),
    "namespace": (2, {"args": SimpleNamespace(class_names=["cat", "dog"])}),
    "lightning": (2, {"hyper_parameters": {"class_names": ["cat", "dog"]}}),
    "top-level": (2, {"class_names": ["cat", "dog"]}),
    "unnamed": (2, {}),
    "empty": (2, {"args": {"class_names": []}}),
    "single": (2, {"args": {"class_names": "cat"}}),
    "coco": (91, {"args": {"class_names": [name for _, name in converter._COCO_91]}}),
    "bad-count": (4, {"class_names": ["cat", "dog"]}),
    "bad-type": (2, {"class_names": [42, "dog"]}),
    "bad-nul": (2, {"class_names": ["cat\0", "dog"]}),
    "bad-size": (2, {"class_names": ["x" * 65537, "dog"]}),
}
selected = [sys.argv[2]] if len(sys.argv) > 2 else [
    name for name in cases if not name.startswith("bad-")]
for case in selected:
    count, checkpoint = cases[case]
    names = converter.checkpoint_class_names(checkpoint, count)
    converter.write_gguf(root / (case + ".gguf"), "nano", converter.VARIANTS["nano"],
                         {}, {}, "f32", num_classes=count, class_names=names)
