// fpvDESK: see gfx.h.
// SPDX-License-Identifier: GPL-2.0-only
#include "gfx.h"

#include <cstdio>
#include <cstring>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#endif
#include <GLFW/glfw3.h>
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <d3d11.h>
#include <d3dcommon.h>
#include "imgui_impl_dx11.h"
#endif

#ifdef _WIN32
// ImGui's Direct3D file calls D3DCompile, renamed to this (CMakeLists.txt), so that the app does not need the DLL to start
extern "C" HRESULT WINAPI fpvdesk_d3dcompile(LPCVOID src, SIZE_T n, LPCSTR name, const D3D_SHADER_MACRO *defs,
                                             ID3DInclude *inc, LPCSTR entry, LPCSTR target, UINT f1, UINT f2,
                                             ID3DBlob **code, ID3DBlob **errors) {
  static const HMODULE dll = LoadLibraryW(L"d3dcompiler_47.dll");
  using Fn = HRESULT(WINAPI *)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR, UINT,
                               UINT, ID3DBlob **, ID3DBlob **);
  static const auto fn = dll ? reinterpret_cast<Fn>(reinterpret_cast<void *>(GetProcAddress(dll, "D3DCompile"))) : nullptr;
  return fn ? fn(src, n, name, defs, inc, entry, target, f1, f2, code, errors) : E_NOTIMPL;
}
#endif

namespace fpvdesk::gfx {
namespace {
Kind g_kind = Kind::OpenGL;

std::string glfw_why() {
  const char *d = nullptr;
  glfwGetError(&d);
  return d ? d : "no reason given";
}

#ifdef _WIN32
ID3D11Device *g_dev = nullptr;
ID3D11DeviceContext *g_ctx = nullptr;
IDXGISwapChain *g_chain = nullptr;
ID3D11RenderTargetView *g_view = nullptr;
int g_w = 0, g_h = 0;

void make_view() {
  ID3D11Texture2D *back = nullptr;
  if (SUCCEEDED(g_chain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&back))) && back) {
    g_dev->CreateRenderTargetView(back, nullptr, &g_view);
    back->Release();
  }
}
void drop_view() {
  if (g_view) g_view->Release();
  g_view = nullptr;
}

bool open_d3d(GLFWwindow *win, std::string &why) {
  // by name: a Windows without it must still start with OpenGL
  const HMODULE dll = LoadLibraryW(L"d3d11.dll");
  const auto create = dll ? reinterpret_cast<PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN>(
                                reinterpret_cast<void *>(GetProcAddress(dll, "D3D11CreateDeviceAndSwapChain")))
                          : nullptr;
  if (!create || !LoadLibraryW(L"d3dcompiler_47.dll")) {
    why = "Direct3D 11 is missing";
    return false;
  }
  DXGI_SWAP_CHAIN_DESC d{};
  d.BufferCount = 2;
  d.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  d.OutputWindow = glfwGetWin32Window(win);
  d.SampleDesc.Count = 1;
  d.Windowed = TRUE;
  d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
  const D3D_FEATURE_LEVEL want[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
  HRESULT hr = E_FAIL;
  for (const auto type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {  // WARP: drawn by the processor
    D3D_FEATURE_LEVEL got;
    hr = create(nullptr, type, nullptr, 0, want, 2, D3D11_SDK_VERSION, &d, &g_chain, &g_dev, &got, &g_ctx);
    if (SUCCEEDED(hr)) break;
  }
  if (FAILED(hr)) {
    char b[60];
    std::snprintf(b, sizeof b, "Direct3D 11 failed (0x%08lx)", static_cast<unsigned long>(hr));
    why = b;
    return false;
  }
  glfwGetFramebufferSize(win, &g_w, &g_h);
  make_view();
  return g_view != nullptr;
}
#endif
}  // namespace

Kind kind() { return g_kind; }

GLFWwindow *open(Kind k, int w, int h, const char *title, std::string &why) {
  g_kind = k;
  glfwDefaultWindowHints();
  if (k == Kind::OpenGL) {
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GL_TRUE);
#endif
    GLFWwindow *win = glfwCreateWindow(w, h, title, nullptr, nullptr);
    if (!win) {
      why = "OpenGL 3.2: " + glfw_why();
      return nullptr;
    }
    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);
    return win;
  }
#ifdef _WIN32
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
  GLFWwindow *win = glfwCreateWindow(w, h, title, nullptr, nullptr);
  if (!win) {
    why = "window: " + glfw_why();
    return nullptr;
  }
  if (open_d3d(win, why)) return win;
  glfwDestroyWindow(win);
#else
  why = "not on this system";
#endif
  return nullptr;
}

void init_imgui(GLFWwindow *win) {
#ifdef _WIN32
  if (g_kind == Kind::Direct3D) {
    ImGui_ImplGlfw_InitForOther(win, true);
    ImGui_ImplDX11_Init(g_dev, g_ctx);
    return;
  }
#endif
  ImGui_ImplGlfw_InitForOpenGL(win, true);
  ImGui_ImplOpenGL3_Init("#version 150");
}

void new_frame() {
#ifdef _WIN32
  if (g_kind == Kind::Direct3D) {
    ImGui_ImplDX11_NewFrame();
    return;
  }
#endif
  ImGui_ImplOpenGL3_NewFrame();
}

void render(GLFWwindow *win) {
  int w, h;
  glfwGetFramebufferSize(win, &w, &h);
#ifdef _WIN32
  if (g_kind == Kind::Direct3D) {
    if (w <= 0 || h <= 0) return;  // minimized
    if (w != g_w || h != g_h) {
      drop_view();
      g_chain->ResizeBuffers(0, UINT(w), UINT(h), DXGI_FORMAT_UNKNOWN, 0);
      g_w = w;
      g_h = h;
      make_view();
    }
    if (!g_view) return;
    const float black[4] = {0, 0, 0, 1};
    g_ctx->OMSetRenderTargets(1, &g_view, nullptr);
    g_ctx->ClearRenderTargetView(g_view, black);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    return;
  }
#endif
  glViewport(0, 0, w, h);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void present(GLFWwindow *win) {
#ifdef _WIN32
  if (g_kind == Kind::Direct3D) {
    const HRESULT hr = g_chain->Present(1, 0);
    if (hr != S_OK) Sleep(15);  // hidden or lost: do not spin
    return;
  }
#endif
  glfwSwapBuffers(win);
}

void upload(Texture &t, const uint8_t *rgba, int w, int h, bool smooth) {
#ifdef _WIN32
  if (g_kind == Kind::Direct3D) {  // (ImGui's sampler smooths every texture)
    auto *srv = reinterpret_cast<ID3D11ShaderResourceView *>(t.id);
    if (srv && (t.w != w || t.h != h)) {
      srv->Release();
      srv = nullptr;
      t = {};
    }
    if (!srv) {
      D3D11_TEXTURE2D_DESC d{};
      d.Width = UINT(w);
      d.Height = UINT(h);
      d.MipLevels = d.ArraySize = 1;
      d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
      d.SampleDesc.Count = 1;
      d.Usage = D3D11_USAGE_DEFAULT;
      d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
      const D3D11_SUBRESOURCE_DATA px{rgba, UINT(w) * 4, 0};
      ID3D11Texture2D *tex = nullptr;
      if (FAILED(g_dev->CreateTexture2D(&d, &px, &tex)) || !tex) return;
      g_dev->CreateShaderResourceView(tex, nullptr, &srv);
      tex->Release();
      t = {reinterpret_cast<uint64_t>(srv), w, h};
      return;
    }
    ID3D11Resource *res = nullptr;
    srv->GetResource(&res);
    if (res) {
      g_ctx->UpdateSubresource(res, 0, nullptr, rgba, UINT(w) * 4, 0);
      res->Release();
    }
    return;
  }
#endif
  if (!t.id) {
    GLuint id = 0;
    glGenTextures(1, &id);
    t.id = id;
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  glBindTexture(GL_TEXTURE_2D, GLuint(t.id));
  if (t.w != w || t.h != h) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  else glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  t.w = w;
  t.h = h;
}

bool read_pixels(int w, int h, uint8_t *rgb) {
  if (g_kind != Kind::OpenGL) return false;
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb);
  return true;
}

void shutdown(GLFWwindow *win) {
#ifdef _WIN32
  if (g_kind == Kind::Direct3D) {
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    drop_view();
    if (g_chain) g_chain->Release();
    if (g_ctx) g_ctx->Release();
    if (g_dev) g_dev->Release();
    glfwDestroyWindow(win);
    return;
  }
#endif
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
  glfwDestroyWindow(win);
}
}  // namespace fpvdesk::gfx
