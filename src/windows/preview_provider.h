#pragma once
#include "input/bounded_stream.h"
#include <windows.h>
#include <unknwn.h>

namespace mcoimg {
HRESULT CreatePreviewProvider(InputKind kind, REFIID iid, void** output) noexcept;
}
