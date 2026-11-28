#pragma once

#include <glad/gl.h>

#include <utility>

template <typename Deleter>
class ScopedGLHandle
{
public:
    ScopedGLHandle() = default;
    explicit ScopedGLHandle(GLuint id) : m_id(id) {}

    ~ScopedGLHandle()
    {
        reset();
    }

    ScopedGLHandle(const ScopedGLHandle&) = delete;
    ScopedGLHandle& operator=(const ScopedGLHandle&) = delete;

    ScopedGLHandle(ScopedGLHandle&& other) noexcept
        : m_id(std::exchange(other.m_id, 0))
    {
    }

    ScopedGLHandle& operator=(ScopedGLHandle&& other) noexcept
    {
        if (this != &other)
        {
            reset();
            m_id = std::exchange(other.m_id, 0);
        }
        return *this;
    }

    GLuint get() const { return m_id; }
    GLuint* ptr() { return &m_id; }
    explicit operator bool() const { return m_id != 0; }

    GLuint release() noexcept
    {
        return std::exchange(m_id, 0);
    }

    void reset(GLuint newId = 0) noexcept
    {
        if (m_id != 0)
            Deleter::destroy(m_id);
        m_id = newId;
    }

private:
    GLuint m_id = 0;
};

struct GLBufferDeleter { static void destroy(GLuint id) noexcept { glDeleteBuffers(1, &id); } };
struct GLVertexArrayDeleter { static void destroy(GLuint id) noexcept { glDeleteVertexArrays(1, &id); } };
struct GLFramebufferDeleter { static void destroy(GLuint id) noexcept { glDeleteFramebuffers(1, &id); } };
struct GLRenderbufferDeleter { static void destroy(GLuint id) noexcept { glDeleteRenderbuffers(1, &id); } };
struct GLTextureDeleter { static void destroy(GLuint id) noexcept { glDeleteTextures(1, &id); } };
struct GLQueryDeleter { static void destroy(GLuint id) noexcept { glDeleteQueries(1, &id); } };

using ScopedBuffer = ScopedGLHandle<GLBufferDeleter>;
using ScopedVertexArray = ScopedGLHandle<GLVertexArrayDeleter>;
using ScopedFramebuffer = ScopedGLHandle<GLFramebufferDeleter>;
using ScopedRenderbuffer = ScopedGLHandle<GLRenderbufferDeleter>;
using ScopedTexture = ScopedGLHandle<GLTextureDeleter>;
using ScopedQuery = ScopedGLHandle<GLQueryDeleter>;
