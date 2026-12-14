#pragma once
#include <windows.h>
#include <new>
#include <stdexcept>

namespace mcoimg {
template<class Action> HRESULT ComBoundary(Action action) noexcept {
    try { return action(); }
    catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
    catch (const std::invalid_argument&) { return E_INVALIDARG; }
    catch (const std::exception&) { return E_FAIL; }
    catch (...) { return E_UNEXPECTED; }
}
}
