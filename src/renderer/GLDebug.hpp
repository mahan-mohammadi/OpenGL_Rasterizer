#pragma once

#include <glad/gl.h>

#include <cstdint>
#include <iostream>
#include <string_view>

namespace GLDebug
{
    inline bool& enabledFlag()
    {
        static bool enabled = false;
        return enabled;
    }

    inline bool hasDebugGroups()
    {
        return GLAD_GL_KHR_debug != 0 && glPushDebugGroup != nullptr && glPopDebugGroup != nullptr;
    }

    inline void APIENTRY callback(
        GLenum source,
        GLenum type,
        GLuint id,
        GLenum severity,
        GLsizei,
        const GLchar* message,
        const void*
    )
    {
        if (severity == GL_DEBUG_SEVERITY_NOTIFICATION)
            return;
        // Ignore harmless driver spam.
        if (id == 131169 || id == 131185 || id == 131218 || id == 131204)
            return;

        const char* srcStr = (source == GL_DEBUG_SOURCE_API) ? "API" :
                             (source == GL_DEBUG_SOURCE_SHADER_COMPILER) ? "Shader" :
                             (source == GL_DEBUG_SOURCE_APPLICATION) ? "App" : "Other";
        const char* typeStr = (type == GL_DEBUG_TYPE_ERROR) ? "Error" :
                              (type == GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR) ? "UB" :
                              (type == GL_DEBUG_TYPE_PERFORMANCE) ? "Perf" :
                              (type == GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR) ? "Deprecated" : "Msg";
        const char* sevStr = (severity == GL_DEBUG_SEVERITY_HIGH) ? "HIGH" :
                             (severity == GL_DEBUG_SEVERITY_MEDIUM) ? "MED" : "LOW";

        std::cerr << "[GL " << sevStr << " | " << srcStr << " | " << typeStr << " #" << id << "] "
                  << (message ? message : "") << '\n';
    }

    inline void install(bool enableVerbose = false)
    {
        if (GLAD_GL_KHR_debug == 0 || glDebugMessageCallback == nullptr)
            return;
        glEnable(GL_DEBUG_OUTPUT);
        if (enableVerbose)
            glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(callback, nullptr);
        if (glDebugMessageControl)
        {
            glDebugMessageControl(
                GL_DONT_CARE, GL_DONT_CARE,
                enableVerbose ? GL_DONT_CARE : GL_DEBUG_SEVERITY_NOTIFICATION,
                0, nullptr, enableVerbose ? GL_TRUE : GL_FALSE
            );
        }
        enabledFlag() = true;
    }

    class ScopedGroup
    {
    public:
        explicit ScopedGroup(std::string_view label, GLuint id = 0)
            : m_active(hasDebugGroups())
        {
            if (m_active)
            {
                glPushDebugGroup(
                    GL_DEBUG_SOURCE_APPLICATION,
                    id,
                    static_cast<GLsizei>(label.size()),
                    label.data()
                );
            }
        }

        ~ScopedGroup()
        {
            if (m_active)
                glPopDebugGroup();
        }

        ScopedGroup(const ScopedGroup&) = delete;
        ScopedGroup& operator=(const ScopedGroup&) = delete;

    private:
        bool m_active = false;
    };
}
