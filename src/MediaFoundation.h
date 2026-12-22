#pragma once
// Media Foundation needs GDI types and Windows 8 constants. PCH.h defines NOGDI and
// CommonLibSSE sets WINVER to Windows 7, so files including this header are built
// without the precompiled header (see CMakeLists.txt). Include it first.
#ifdef NOGDI
#error Build this file without PCH.h
#endif
#undef WINVER
#undef _WIN32_WINNT
#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>
#include <strmif.h> // ICodecAPI
#include <codecapi.h>
