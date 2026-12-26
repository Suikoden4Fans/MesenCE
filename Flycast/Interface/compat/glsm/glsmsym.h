#pragma once
//OpenGL for Flycast's renderer (Linux only: Windows uses DirectX 11). The functions have their own names, because the program's own
//OpenGL renderer uses the same header, and must not use the same variables. DreamcastVideo.cpp loads them.
#include "../../../../Linux/include/glad/gl.h"

//Only in newer versions of OpenGL than those of the header above: the engine checks the version before it calls them
#ifndef GL_LOW_FLOAT
#define GL_LOW_FLOAT 0x8DF0
#define GL_MEDIUM_FLOAT 0x8DF1
#define GL_HIGH_FLOAT 0x8DF2
#endif
#ifndef GL_TEXTURE_LOD_BIAS
#define GL_TEXTURE_LOD_BIAS 0x8501
#endif

#define GL_RGB565 0x8D62
#define GL_IMPLEMENTATION_COLOR_READ_FORMAT 0x8B9B
#define GL_IMPLEMENTATION_COLOR_READ_TYPE 0x8B9A

namespace DreamcastGl
{
	extern void (*ClearDepthf)(GLfloat);
	extern void (*GetShaderPrecisionFormat)(GLenum, GLenum, GLint*, GLint*);
	extern void (*TexStorage2D)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
	extern decltype(glad_glActiveTexture) ActiveTexture;
	extern decltype(glad_glAttachShader) AttachShader;
	extern decltype(glad_glBindAttribLocation) BindAttribLocation;
	extern decltype(glad_glBindBuffer) BindBuffer;
	extern decltype(glad_glBindFragDataLocation) BindFragDataLocation;
	extern decltype(glad_glBindFramebuffer) BindFramebuffer;
	extern decltype(glad_glBindRenderbuffer) BindRenderbuffer;
	extern decltype(glad_glBindTexture) BindTexture;
	extern decltype(glad_glBindVertexArray) BindVertexArray;
	extern decltype(glad_glBlendFunc) BlendFunc;
	extern decltype(glad_glBlitFramebuffer) BlitFramebuffer;
	extern decltype(glad_glBufferData) BufferData;
	extern decltype(glad_glBufferSubData) BufferSubData;
	extern decltype(glad_glCheckFramebufferStatus) CheckFramebufferStatus;
	extern decltype(glad_glClear) Clear;
	extern decltype(glad_glClearColor) ClearColor;
	extern decltype(glad_glClearStencil) ClearStencil;
	extern decltype(glad_glColorMask) ColorMask;
	extern decltype(glad_glCompileShader) CompileShader;
	extern decltype(glad_glCreateProgram) CreateProgram;
	extern decltype(glad_glCreateShader) CreateShader;
	extern decltype(glad_glCullFace) CullFace;
	extern decltype(glad_glDeleteBuffers) DeleteBuffers;
	extern decltype(glad_glDeleteFramebuffers) DeleteFramebuffers;
	extern decltype(glad_glDeleteProgram) DeleteProgram;
	extern decltype(glad_glDeleteRenderbuffers) DeleteRenderbuffers;
	extern decltype(glad_glDeleteShader) DeleteShader;
	extern decltype(glad_glDeleteTextures) DeleteTextures;
	extern decltype(glad_glDeleteVertexArrays) DeleteVertexArrays;
	extern decltype(glad_glDepthFunc) DepthFunc;
	extern decltype(glad_glDepthMask) DepthMask;
	extern decltype(glad_glDetachShader) DetachShader;
	extern decltype(glad_glDisable) Disable;
	extern decltype(glad_glDisableVertexAttribArray) DisableVertexAttribArray;
	extern decltype(glad_glDrawArrays) DrawArrays;
	extern decltype(glad_glDrawElements) DrawElements;
	extern decltype(glad_glEnable) Enable;
	extern decltype(glad_glEnableVertexAttribArray) EnableVertexAttribArray;
	extern decltype(glad_glFinish) Finish;
	extern decltype(glad_glFramebufferRenderbuffer) FramebufferRenderbuffer;
	extern decltype(glad_glFramebufferTexture2D) FramebufferTexture2D;
	extern decltype(glad_glGenBuffers) GenBuffers;
	extern decltype(glad_glGenFramebuffers) GenFramebuffers;
	extern decltype(glad_glGenRenderbuffers) GenRenderbuffers;
	extern decltype(glad_glGenTextures) GenTextures;
	extern decltype(glad_glGenVertexArrays) GenVertexArrays;
	extern decltype(glad_glGenerateMipmap) GenerateMipmap;
	extern decltype(glad_glGetError) GetError;
	extern decltype(glad_glGetFloatv) GetFloatv;
	extern decltype(glad_glGetIntegerv) GetIntegerv;
	extern decltype(glad_glGetProgramInfoLog) GetProgramInfoLog;
	extern decltype(glad_glGetProgramiv) GetProgramiv;
	extern decltype(glad_glGetShaderInfoLog) GetShaderInfoLog;
	extern decltype(glad_glGetShaderiv) GetShaderiv;
	extern decltype(glad_glGetString) GetString;
	extern decltype(glad_glGetStringi) GetStringi;
	extern decltype(glad_glGetUniformLocation) GetUniformLocation;
	extern decltype(glad_glHint) Hint;
	extern decltype(glad_glLinkProgram) LinkProgram;
	extern decltype(glad_glPixelStorei) PixelStorei;
	extern decltype(glad_glPrimitiveRestartIndex) PrimitiveRestartIndex;
	extern decltype(glad_glReadPixels) ReadPixels;
	extern decltype(glad_glRenderbufferStorage) RenderbufferStorage;
	extern decltype(glad_glScissor) Scissor;
	extern decltype(glad_glShaderSource) ShaderSource;
	extern decltype(glad_glStencilFunc) StencilFunc;
	extern decltype(glad_glStencilMask) StencilMask;
	extern decltype(glad_glStencilOp) StencilOp;
	extern decltype(glad_glTexImage2D) TexImage2D;
	extern decltype(glad_glTexParameterf) TexParameterf;
	extern decltype(glad_glTexParameterfv) TexParameterfv;
	extern decltype(glad_glTexParameteri) TexParameteri;
	extern decltype(glad_glTexSubImage2D) TexSubImage2D;
	extern decltype(glad_glUniform1f) Uniform1f;
	extern decltype(glad_glUniform1i) Uniform1i;
	extern decltype(glad_glUniform2fv) Uniform2fv;
	extern decltype(glad_glUniform3fv) Uniform3fv;
	extern decltype(glad_glUniform4f) Uniform4f;
	extern decltype(glad_glUniform4fv) Uniform4fv;
	extern decltype(glad_glUniformMatrix4fv) UniformMatrix4fv;
	extern decltype(glad_glUseProgram) UseProgram;
	extern decltype(glad_glVertexAttribPointer) VertexAttribPointer;
	extern decltype(glad_glViewport) Viewport;
}

#define glClearDepthf DreamcastGl::ClearDepthf
#define glGetShaderPrecisionFormat DreamcastGl::GetShaderPrecisionFormat
#define glTexStorage2D DreamcastGl::TexStorage2D

#undef glActiveTexture
#define glActiveTexture DreamcastGl::ActiveTexture
#undef glAttachShader
#define glAttachShader DreamcastGl::AttachShader
#undef glBindAttribLocation
#define glBindAttribLocation DreamcastGl::BindAttribLocation
#undef glBindBuffer
#define glBindBuffer DreamcastGl::BindBuffer
#undef glBindFragDataLocation
#define glBindFragDataLocation DreamcastGl::BindFragDataLocation
#undef glBindFramebuffer
#define glBindFramebuffer DreamcastGl::BindFramebuffer
#undef glBindRenderbuffer
#define glBindRenderbuffer DreamcastGl::BindRenderbuffer
#undef glBindTexture
#define glBindTexture DreamcastGl::BindTexture
#undef glBindVertexArray
#define glBindVertexArray DreamcastGl::BindVertexArray
#undef glBlendFunc
#define glBlendFunc DreamcastGl::BlendFunc
#undef glBlitFramebuffer
#define glBlitFramebuffer DreamcastGl::BlitFramebuffer
#undef glBufferData
#define glBufferData DreamcastGl::BufferData
#undef glBufferSubData
#define glBufferSubData DreamcastGl::BufferSubData
#undef glCheckFramebufferStatus
#define glCheckFramebufferStatus DreamcastGl::CheckFramebufferStatus
#undef glClear
#define glClear DreamcastGl::Clear
#undef glClearColor
#define glClearColor DreamcastGl::ClearColor
#undef glClearStencil
#define glClearStencil DreamcastGl::ClearStencil
#undef glColorMask
#define glColorMask DreamcastGl::ColorMask
#undef glCompileShader
#define glCompileShader DreamcastGl::CompileShader
#undef glCreateProgram
#define glCreateProgram DreamcastGl::CreateProgram
#undef glCreateShader
#define glCreateShader DreamcastGl::CreateShader
#undef glCullFace
#define glCullFace DreamcastGl::CullFace
#undef glDeleteBuffers
#define glDeleteBuffers DreamcastGl::DeleteBuffers
#undef glDeleteFramebuffers
#define glDeleteFramebuffers DreamcastGl::DeleteFramebuffers
#undef glDeleteProgram
#define glDeleteProgram DreamcastGl::DeleteProgram
#undef glDeleteRenderbuffers
#define glDeleteRenderbuffers DreamcastGl::DeleteRenderbuffers
#undef glDeleteShader
#define glDeleteShader DreamcastGl::DeleteShader
#undef glDeleteTextures
#define glDeleteTextures DreamcastGl::DeleteTextures
#undef glDeleteVertexArrays
#define glDeleteVertexArrays DreamcastGl::DeleteVertexArrays
#undef glDepthFunc
#define glDepthFunc DreamcastGl::DepthFunc
#undef glDepthMask
#define glDepthMask DreamcastGl::DepthMask
#undef glDetachShader
#define glDetachShader DreamcastGl::DetachShader
#undef glDisable
#define glDisable DreamcastGl::Disable
#undef glDisableVertexAttribArray
#define glDisableVertexAttribArray DreamcastGl::DisableVertexAttribArray
#undef glDrawArrays
#define glDrawArrays DreamcastGl::DrawArrays
#undef glDrawElements
#define glDrawElements DreamcastGl::DrawElements
#undef glEnable
#define glEnable DreamcastGl::Enable
#undef glEnableVertexAttribArray
#define glEnableVertexAttribArray DreamcastGl::EnableVertexAttribArray
#undef glFinish
#define glFinish DreamcastGl::Finish
#undef glFramebufferRenderbuffer
#define glFramebufferRenderbuffer DreamcastGl::FramebufferRenderbuffer
#undef glFramebufferTexture2D
#define glFramebufferTexture2D DreamcastGl::FramebufferTexture2D
#undef glGenBuffers
#define glGenBuffers DreamcastGl::GenBuffers
#undef glGenFramebuffers
#define glGenFramebuffers DreamcastGl::GenFramebuffers
#undef glGenRenderbuffers
#define glGenRenderbuffers DreamcastGl::GenRenderbuffers
#undef glGenTextures
#define glGenTextures DreamcastGl::GenTextures
#undef glGenVertexArrays
#define glGenVertexArrays DreamcastGl::GenVertexArrays
#undef glGenerateMipmap
#define glGenerateMipmap DreamcastGl::GenerateMipmap
#undef glGetError
#define glGetError DreamcastGl::GetError
#undef glGetFloatv
#define glGetFloatv DreamcastGl::GetFloatv
#undef glGetIntegerv
#define glGetIntegerv DreamcastGl::GetIntegerv
#undef glGetProgramInfoLog
#define glGetProgramInfoLog DreamcastGl::GetProgramInfoLog
#undef glGetProgramiv
#define glGetProgramiv DreamcastGl::GetProgramiv
#undef glGetShaderInfoLog
#define glGetShaderInfoLog DreamcastGl::GetShaderInfoLog
#undef glGetShaderiv
#define glGetShaderiv DreamcastGl::GetShaderiv
#undef glGetString
#define glGetString DreamcastGl::GetString
#undef glGetStringi
#define glGetStringi DreamcastGl::GetStringi
#undef glGetUniformLocation
#define glGetUniformLocation DreamcastGl::GetUniformLocation
#undef glHint
#define glHint DreamcastGl::Hint
#undef glLinkProgram
#define glLinkProgram DreamcastGl::LinkProgram
#undef glPixelStorei
#define glPixelStorei DreamcastGl::PixelStorei
#undef glPrimitiveRestartIndex
#define glPrimitiveRestartIndex DreamcastGl::PrimitiveRestartIndex
#undef glReadPixels
#define glReadPixels DreamcastGl::ReadPixels
#undef glRenderbufferStorage
#define glRenderbufferStorage DreamcastGl::RenderbufferStorage
#undef glScissor
#define glScissor DreamcastGl::Scissor
#undef glShaderSource
#define glShaderSource DreamcastGl::ShaderSource
#undef glStencilFunc
#define glStencilFunc DreamcastGl::StencilFunc
#undef glStencilMask
#define glStencilMask DreamcastGl::StencilMask
#undef glStencilOp
#define glStencilOp DreamcastGl::StencilOp
#undef glTexImage2D
#define glTexImage2D DreamcastGl::TexImage2D
#undef glTexParameterf
#define glTexParameterf DreamcastGl::TexParameterf
#undef glTexParameterfv
#define glTexParameterfv DreamcastGl::TexParameterfv
#undef glTexParameteri
#define glTexParameteri DreamcastGl::TexParameteri
#undef glTexSubImage2D
#define glTexSubImage2D DreamcastGl::TexSubImage2D
#undef glUniform1f
#define glUniform1f DreamcastGl::Uniform1f
#undef glUniform1i
#define glUniform1i DreamcastGl::Uniform1i
#undef glUniform2fv
#define glUniform2fv DreamcastGl::Uniform2fv
#undef glUniform3fv
#define glUniform3fv DreamcastGl::Uniform3fv
#undef glUniform4f
#define glUniform4f DreamcastGl::Uniform4f
#undef glUniform4fv
#define glUniform4fv DreamcastGl::Uniform4fv
#undef glUniformMatrix4fv
#define glUniformMatrix4fv DreamcastGl::UniformMatrix4fv
#undef glUseProgram
#define glUseProgram DreamcastGl::UseProgram
#undef glVertexAttribPointer
#define glVertexAttribPointer DreamcastGl::VertexAttribPointer
#undef glViewport
#define glViewport DreamcastGl::Viewport

//All of the functions above, for the code that loads them
#define DREAMCAST_GL_FUNCTIONS(X) \
	X(ClearDepthf) X(GetShaderPrecisionFormat) X(TexStorage2D) \
	X(ActiveTexture) X(AttachShader) X(BindAttribLocation) X(BindBuffer) X(BindFragDataLocation) X(BindFramebuffer) \
	X(BindRenderbuffer) X(BindTexture) X(BindVertexArray) X(BlendFunc) X(BlitFramebuffer) X(BufferData) X(BufferSubData) \
	X(CheckFramebufferStatus) X(Clear) X(ClearColor) X(ClearStencil) X(ColorMask) X(CompileShader) X(CreateProgram) \
	X(CreateShader) X(CullFace) X(DeleteBuffers) X(DeleteFramebuffers) X(DeleteProgram) X(DeleteRenderbuffers) X(DeleteShader) \
	X(DeleteTextures) X(DeleteVertexArrays) X(DepthFunc) X(DepthMask) X(DetachShader) X(Disable) X(DisableVertexAttribArray) \
	X(DrawArrays) X(DrawElements) X(Enable) X(EnableVertexAttribArray) X(Finish) X(FramebufferRenderbuffer) \
	X(FramebufferTexture2D) X(GenBuffers) X(GenFramebuffers) X(GenRenderbuffers) X(GenTextures) X(GenVertexArrays) \
	X(GenerateMipmap) X(GetError) X(GetFloatv) X(GetIntegerv) X(GetProgramInfoLog) X(GetProgramiv) X(GetShaderInfoLog) \
	X(GetShaderiv) X(GetString) X(GetStringi) X(GetUniformLocation) X(Hint) X(LinkProgram) X(PixelStorei) \
	X(PrimitiveRestartIndex) X(ReadPixels) X(RenderbufferStorage) X(Scissor) X(ShaderSource) X(StencilFunc) X(StencilMask) \
	X(StencilOp) X(TexImage2D) X(TexParameterf) X(TexParameterfv) X(TexParameteri) X(TexSubImage2D) X(Uniform1f) X(Uniform1i) \
	X(Uniform2fv) X(Uniform3fv) X(Uniform4f) X(Uniform4fv) X(UniformMatrix4fv) X(UseProgram) X(VertexAttribPointer) X(Viewport)
