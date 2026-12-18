#pragma once

#include <SDL_opengl.h>

#include <string>

// The OpenGL 3.3 functions this program uses, loaded at runtime through SDL.
namespace ghost_gl::gl {

// GL 1.1 entry points have no PFN typedef in glext.h; derive them from the
// function declarations in GL/gl.h.
using ViewportProc = decltype(&glViewport);
using ClearColorProc = decltype(&glClearColor);
using ClearProc = decltype(&glClear);
using EnableProc = decltype(&glEnable);
using BlendFuncProc = decltype(&glBlendFunc);
using GenTexturesProc = decltype(&glGenTextures);
using BindTextureProc = decltype(&glBindTexture);
using TexImage2DProc = decltype(&glTexImage2D);
using TexParameteriProc = decltype(&glTexParameteri);
using PixelStoreiProc = decltype(&glPixelStorei);
using DeleteTexturesProc = decltype(&glDeleteTextures);
using DrawArraysProc = decltype(&glDrawArrays);
using ReadPixelsProc = decltype(&glReadPixels);

extern ViewportProc Viewport;
extern ClearColorProc ClearColor;
extern ClearProc Clear;
extern EnableProc Enable;
extern BlendFuncProc BlendFunc;

extern PFNGLCREATESHADERPROC CreateShader;
extern PFNGLSHADERSOURCEPROC ShaderSource;
extern PFNGLCOMPILESHADERPROC CompileShader;
extern PFNGLGETSHADERIVPROC GetShaderiv;
extern PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog;
extern PFNGLDELETESHADERPROC DeleteShader;

extern PFNGLCREATEPROGRAMPROC CreateProgram;
extern PFNGLATTACHSHADERPROC AttachShader;
extern PFNGLLINKPROGRAMPROC LinkProgram;
extern PFNGLGETPROGRAMIVPROC GetProgramiv;
extern PFNGLGETPROGRAMINFOLOGPROC GetProgramInfoLog;
extern PFNGLDELETEPROGRAMPROC DeleteProgram;
extern PFNGLUSEPROGRAMPROC UseProgram;

extern PFNGLGENVERTEXARRAYSPROC GenVertexArrays;
extern PFNGLBINDVERTEXARRAYPROC BindVertexArray;
extern PFNGLDELETEVERTEXARRAYSPROC DeleteVertexArrays;

extern PFNGLGENBUFFERSPROC GenBuffers;
extern PFNGLBINDBUFFERPROC BindBuffer;
extern PFNGLBUFFERDATAPROC BufferData;
extern PFNGLDELETEBUFFERSPROC DeleteBuffers;

extern PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer;
extern PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray;

extern PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation;
extern PFNGLUNIFORM2FPROC Uniform2f;
extern PFNGLUNIFORM3FPROC Uniform3f;
extern PFNGLUNIFORM1IPROC Uniform1i;

extern GenTexturesProc GenTextures;
extern BindTextureProc BindTexture;
extern TexImage2DProc TexImage2D;
extern TexParameteriProc TexParameteri;
extern PFNGLACTIVETEXTUREPROC ActiveTexture;
extern PixelStoreiProc PixelStorei;
extern DeleteTexturesProc DeleteTextures;

extern DrawArraysProc DrawArrays;
extern ReadPixelsProc ReadPixels;

bool load(std::string& error);

}  // namespace ghost_gl::gl
