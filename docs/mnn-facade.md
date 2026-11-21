# MNN core C89 facade

Use `ailo/mnn.h` for low-level MNN sessions, tensors, Express graphs and CV
operations. `ailo/mnn_extension.h` supplies C callbacks for custom Express
modules and optimizers. The generated bridge covers the 20 installed core
headers in the pinned Linux CPU/Vulkan profile. Separately packaged toolkits
such as training, the converter and LLM are outside that installed core SDK.

C calls return `ailo_status` for bridge failures and use an output argument
for the native result. Native object values and copied container entries are
owned. Views into native sessions, records and containers follow the native
owner's lifetime. Shared-handle adoption transfers ownership on success and
clears the source pointer. Unregister callbacks before freeing the closure
or its user state. Raw native APIs preserve upstream preconditions.

MNN 3.6.2 declares six Matrix methods without delivering definitions in the
core archive. `I`, `InvalidMatrix`, `dump`, `getMaxScale`, `getMinScale` and
`getMinMaxScales` return `AILO_UNSUPPORTED`. Vulkan shared-context operations
return the same status when the Vulkan backend is absent. The compiler
[inventory](mnn-upstream-api.json), generator and shared export allowlist
are verified by CTest.
