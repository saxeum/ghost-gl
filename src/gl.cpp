#include "gl.hpp"

#include <SDL.h>

namespace ghost_gl::gl {

ViewportProc Viewport = nullptr;
ClearColorProc ClearColor = nullptr;
ClearProc Clear = nullptr;
EnableProc Enable = nullptr;
BlendFuncProc BlendFunc = nullptr;

PFNGLCREATESHADERPROC CreateShader = nullptr;
PFNGLSHADERSOURCEPROC ShaderSource = nullptr;
PFNGLCOMPILESHADERPROC CompileShader = nullptr;
PFNGLGETSHADERIVPROC GetShaderiv = nullptr;
PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog = nullptr;
PFNGLDELETESHADERPROC DeleteShader = nullptr;

PFNGLCREATEPROGRAMPROC CreateProgram = nullptr;
PFNGLATTACHSHADERPROC AttachShader = nullptr;
PFNGLLINKPROGRAMPROC LinkProgram = nullptr;
PFNGLGETPROGRAMIVPROC GetProgramiv = nullptr;
PFNGLGETPROGRAMINFOLOGPROC GetProgramInfoLog = nullptr;
PFNGLDELETEPROGRAMPROC DeleteProgram = nullptr;
PFNGLUSEPROGRAMPROC UseProgram = nullptr;

PFNGLGENVERTEXARRAYSPROC GenVertexArrays = nullptr;
PFNGLBINDVERTEXARRAYPROC BindVertexArray = nullptr;
PFNGLDELETEVERTEXARRAYSPROC DeleteVertexArrays = nullptr;

PFNGLGENBUFFERSPROC GenBuffers = nullptr;
PFNGLBINDBUFFERPROC BindBuffer = nullptr;
PFNGLBUFFERDATAPROC BufferData = nullptr;
PFNGLDELETEBUFFERSPROC DeleteBuffers = nullptr;

PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer = nullptr;
PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray = nullptr;

PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation = nullptr;
PFNGLUNIFORM2FPROC Uniform2f = nullptr;
PFNGLUNIFORM3FPROC Uniform3f = nullptr;
PFNGLUNIFORM1IPROC Uniform1i = nullptr;

GenTexturesProc GenTextures = nullptr;
BindTextureProc BindTexture = nullptr;
TexImage2DProc TexImage2D = nullptr;
TexParameteriProc TexParameteri = nullptr;
PFNGLACTIVETEXTUREPROC ActiveTexture = nullptr;
PixelStoreiProc PixelStorei = nullptr;
DeleteTexturesProc DeleteTextures = nullptr;

DrawArraysProc DrawArrays = nullptr;
ReadPixelsProc ReadPixels = nullptr;

namespace {

template <typename Fn>
bool load_fn(Fn& fn, const char* name, std::string& error) {
  fn = reinterpret_cast<Fn>(SDL_GL_GetProcAddress(name));
  if (fn == nullptr) {
    error = std::string("missing OpenGL function: ") + name;
    return false;
  }
  return true;
}

}  // namespace

bool load(std::string& error) {
  return load_fn(Viewport, "glViewport", error) && load_fn(ClearColor, "glClearColor", error) &&
         load_fn(Clear, "glClear", error) && load_fn(Enable, "glEnable", error) &&
         load_fn(BlendFunc, "glBlendFunc", error) &&
         load_fn(CreateShader, "glCreateShader", error) &&
         load_fn(ShaderSource, "glShaderSource", error) &&
         load_fn(CompileShader, "glCompileShader", error) &&
         load_fn(GetShaderiv, "glGetShaderiv", error) &&
         load_fn(GetShaderInfoLog, "glGetShaderInfoLog", error) &&
         load_fn(DeleteShader, "glDeleteShader", error) &&
         load_fn(CreateProgram, "glCreateProgram", error) &&
         load_fn(AttachShader, "glAttachShader", error) &&
         load_fn(LinkProgram, "glLinkProgram", error) &&
         load_fn(GetProgramiv, "glGetProgramiv", error) &&
         load_fn(GetProgramInfoLog, "glGetProgramInfoLog", error) &&
         load_fn(DeleteProgram, "glDeleteProgram", error) &&
         load_fn(UseProgram, "glUseProgram", error) &&
         load_fn(GenVertexArrays, "glGenVertexArrays", error) &&
         load_fn(BindVertexArray, "glBindVertexArray", error) &&
         load_fn(DeleteVertexArrays, "glDeleteVertexArrays", error) &&
         load_fn(GenBuffers, "glGenBuffers", error) && load_fn(BindBuffer, "glBindBuffer", error) &&
         load_fn(BufferData, "glBufferData", error) &&
         load_fn(DeleteBuffers, "glDeleteBuffers", error) &&
         load_fn(VertexAttribPointer, "glVertexAttribPointer", error) &&
         load_fn(EnableVertexAttribArray, "glEnableVertexAttribArray", error) &&
         load_fn(GetUniformLocation, "glGetUniformLocation", error) &&
         load_fn(Uniform2f, "glUniform2f", error) && load_fn(Uniform3f, "glUniform3f", error) &&
         load_fn(Uniform1i, "glUniform1i", error) && load_fn(GenTextures, "glGenTextures", error) &&
         load_fn(BindTexture, "glBindTexture", error) &&
         load_fn(TexImage2D, "glTexImage2D", error) &&
         load_fn(TexParameteri, "glTexParameteri", error) &&
         load_fn(ActiveTexture, "glActiveTexture", error) &&
         load_fn(PixelStorei, "glPixelStorei", error) &&
         load_fn(DeleteTextures, "glDeleteTextures", error) &&
         load_fn(DrawArrays, "glDrawArrays", error) && load_fn(ReadPixels, "glReadPixels", error);
}

}  // namespace ghost_gl::gl
