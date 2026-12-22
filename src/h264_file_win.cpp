// fpvDESK: from Play RX (github.com/scerstt/PlayRX, src/dvr/h264_file.cpp, GPL-2.0).
// SPDX-License-Identifier: GPL-2.0-only
// H.264 MP4 through Media Foundation's sink writer: see h264_file.h.
#include "h264_file.h"

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <codecapi.h>

#include <atomic>
#include <type_traits>
#include <cstdio>
#include <cstring>

namespace fpvdesk {

namespace {
std::atomic<int> g_mf{0};

// Media Foundation, loaded when recording starts rather than linked: Windows "N" editions don't have it (without the
// Media Feature Pack), and the app must still start there; only recording is missing.
struct Mf {
  HRESULT(WINAPI *Startup)(ULONG, DWORD) = nullptr;
  HRESULT(WINAPI *Shutdown)() = nullptr;
  HRESULT(WINAPI *CreateAttributes)(IMFAttributes **, UINT32) = nullptr;
  HRESULT(WINAPI *CreateMediaType)(IMFMediaType **) = nullptr;
  HRESULT(WINAPI *CreateMemoryBuffer)(DWORD, IMFMediaBuffer **) = nullptr;
  HRESULT(WINAPI *CreateSample)(IMFSample **) = nullptr;
  HRESULT(WINAPI *CreateSinkWriterFromURL)(LPCWSTR, IMFByteStream *, IMFAttributes *, IMFSinkWriter **) = nullptr;
  bool ok = false;
  Mf() {
    HMODULE plat = LoadLibraryW(L"mfplat.dll"), rw = LoadLibraryW(L"mfreadwrite.dll");
    if (!plat || !rw) return;
    const auto get = [](HMODULE m, const char *n, auto &f) {
      f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(reinterpret_cast<void *>(GetProcAddress(m, n)));
      return f != nullptr;
    };
    ok = get(plat, "MFStartup", Startup) && get(plat, "MFShutdown", Shutdown) &&
         get(plat, "MFCreateAttributes", CreateAttributes) && get(plat, "MFCreateMediaType", CreateMediaType) &&
         get(plat, "MFCreateMemoryBuffer", CreateMemoryBuffer) && get(plat, "MFCreateSample", CreateSample) &&
         get(rw, "MFCreateSinkWriterFromURL", CreateSinkWriterFromURL);
  }
};
const Mf &mf() {
  static const Mf m;
  return m;
}

template <class T> void release(T *&p) {
  if (p) p->Release();
  p = nullptr;
}

std::string hr_text(const char *what, HRESULT hr) {
  char b[96];
  std::snprintf(b, sizeof b, "%s failed (0x%08lx)", what, static_cast<unsigned long>(hr));
  return b;
}
}  // namespace

bool H264File::startup() {
  if (!mf().ok) return false;
  if (g_mf++ > 0) return true;
  if (FAILED(mf().Startup(MF_VERSION, MFSTARTUP_LITE))) {
    g_mf--;
    return false;
  }
  return true;
}

void H264File::shutdown() {
  if (!mf().ok || g_mf <= 0) return;
  if (--g_mf == 0) mf().Shutdown();
}

H264File::~H264File() { close(); }

bool H264File::open(const std::wstring &path, const Format &f) {
  if (open_as(path, f)) return true;
  if (!f.high) return false;
  Format plain = f;  // an encoder without High profile: its own default
  plain.high = false;
  return open_as(path, plain);
}

bool H264File::open_as(const std::wstring &path, const Format &f) {
  close();
  _f = f;
  _last_t = -1;
  _frames = 0;
  _err.clear();
  if (!mf().ok) {
    _err = "recording needs Windows' Media Foundation (Windows N: install the Media Feature Pack)";
    return false;
  }
  IMFAttributes *attrs = nullptr;
  IMFMediaType *out = nullptr, *in = nullptr;
  HRESULT hr = mf().CreateAttributes(&attrs, 3);
  if (SUCCEEDED(hr)) hr = attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);  // the GPU's encoder if there is one
  if (SUCCEEDED(hr)) hr = attrs->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
  if (SUCCEEDED(hr)) hr = attrs->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_FMPEG4);  // fragmented MP4
  if (SUCCEEDED(hr)) hr = mf().CreateSinkWriterFromURL(path.c_str(), nullptr, attrs, &_w);
  if (FAILED(hr)) {
    _err = hr_text("creating the file", hr);
    release(attrs);
    release(_w);
    return false;
  }
  auto common = [&](IMFMediaType *t) {
    HRESULT r = t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    if (SUCCEEDED(r)) r = t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    if (SUCCEEDED(r)) r = MFSetAttributeSize(t, MF_MT_FRAME_SIZE, f.width, f.height);
    if (SUCCEEDED(r)) r = MFSetAttributeRatio(t, MF_MT_FRAME_RATE, f.fps_num, f.fps_den);
    if (SUCCEEDED(r)) r = MFSetAttributeRatio(t, MF_MT_PIXEL_ASPECT_RATIO, f.par_num, f.par_den);
    return r;
  };
  hr = mf().CreateMediaType(&out);
  if (SUCCEEDED(hr)) hr = common(out);
  if (SUCCEEDED(hr)) hr = out->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
  if (SUCCEEDED(hr)) hr = out->SetUINT32(MF_MT_AVG_BITRATE, f.bitrate);
  if (SUCCEEDED(hr) && f.high) hr = out->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
  if (SUCCEEDED(hr)) hr = _w->AddStream(out, &_stream);
  if (FAILED(hr)) _err = hr_text("setting up H.264", hr);
  if (SUCCEEDED(hr)) hr = mf().CreateMediaType(&in);
  if (SUCCEEDED(hr)) hr = common(in);
  if (SUCCEEDED(hr)) hr = in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);  // B, G, R, x in memory
  if (SUCCEEDED(hr)) hr = in->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(f.width * 4));  // top row first
  if (SUCCEEDED(hr)) hr = _w->SetInputMediaType(_stream, in, nullptr);
  if (FAILED(hr) && _err.empty()) _err = hr_text("setting the picture format", hr);
  if (SUCCEEDED(hr)) hr = _w->BeginWriting();
  if (FAILED(hr) && _err.empty()) _err = hr_text("starting to write", hr);
  release(attrs);
  release(out);
  release(in);
  if (FAILED(hr)) {
    release(_w);
    return false;
  }
  return true;
}

bool H264File::write(const uint8_t *bgrx, int64_t t) {
  if (!_w) return false;
  if (t <= _last_t) t = _last_t + 1;  // times must increase
  const DWORD bytes = static_cast<DWORD>(_f.width) * _f.height * 4;
  IMFMediaBuffer *buf = nullptr;
  IMFSample *s = nullptr;
  HRESULT hr = mf().CreateMemoryBuffer(bytes, &buf);
  BYTE *p = nullptr;
  if (SUCCEEDED(hr)) hr = buf->Lock(&p, nullptr, nullptr);
  if (SUCCEEDED(hr)) {
    std::memcpy(p, bgrx, bytes);
    buf->Unlock();
    hr = buf->SetCurrentLength(bytes);
  }
  if (SUCCEEDED(hr)) hr = mf().CreateSample(&s);
  if (SUCCEEDED(hr)) hr = s->AddBuffer(buf);
  if (SUCCEEDED(hr)) hr = s->SetSampleTime(t);
  if (SUCCEEDED(hr)) hr = s->SetSampleDuration(10000000LL * _f.fps_den / _f.fps_num);
  if (SUCCEEDED(hr)) hr = _w->WriteSample(_stream, s);
  release(s);
  release(buf);
  if (FAILED(hr)) {
    _err = hr_text("writing a picture", hr);
    return false;
  }
  _last_t = t;
  _frames++;
  return true;
}

void H264File::close() {
  if (!_w) return;
  if (_frames) _w->Finalize();  // the last fragment
  release(_w);
}

}  // namespace fpvdesk
