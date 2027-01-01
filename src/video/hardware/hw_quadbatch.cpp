// hw_quadbatch.cpp — Streaming VBO quad batcher (Phase 1.2)

#include "safe/gl.h"

#define GL_GLEXT_PROTOTYPES 1
#if defined(_WIN32) || defined(__MINGW32__)
#define GLEW_STATIC
#include <GL/glew.h>
#endif
#include <GL/gl.h>
#include <GL/glext.h>
#include <cstring>
#include <cstddef>

#include "hw_quadbatch.h"

QuadBatch quadbatch;

QuadBatch::QuadBatch() : vao_id(0), vbo_id(0), quad_count(0) {}

void QuadBatch::Init()
{
    if (vao_id) return;  // already initialized

    safe::GenVertexArrays(1, &vao_id);
    safe::GenBuffers(1, &vbo_id);

    safe::BindVertexArray(vao_id);
    safe::BindBuffer(GL_ARRAY_BUFFER, vbo_id);
    // Pre-allocate max capacity; we will use glBufferSubData to update
    safe::BufferData(GL_ARRAY_BUFFER, sizeof(staging), NULL, GL_DYNAMIC_DRAW);

    // Position at location 0 (aliases gl_Vertex in compat profile)
    safe::VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(QuadVertex),
                          (void*)offsetof(QuadVertex, x));
    safe::EnableVertexAttribArray(0);

    // TexCoord at location 8 (aliases gl_MultiTexCoord0 in compat profile)
    safe::VertexAttribPointer(8, 2, GL_FLOAT, GL_FALSE, sizeof(QuadVertex),
                          (void*)offsetof(QuadVertex, s));
    safe::EnableVertexAttribArray(8);

    // Color at location 3 (aliases gl_Color in compat profile)
    safe::VertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(QuadVertex),
                          (void*)offsetof(QuadVertex, r));
    safe::EnableVertexAttribArray(3);

    safe::BindVertexArray(0);
    safe::BindBuffer(GL_ARRAY_BUFFER, 0);
    quad_count = 0;
}

void QuadBatch::Destroy()
{
    if (vao_id) { safe::DeleteVertexArrays(1, &vao_id); vao_id = 0; }
    if (vbo_id) { safe::DeleteBuffers(1, &vbo_id);       vbo_id = 0; }
    quad_count = 0;
}

bool QuadBatch::AddQuad(const QuadVertex corners[4])
{
    if (quad_count >= QUADBATCH_MAX)
        Flush();
    QuadVertex *dst = &staging[quad_count * 4];
    dst[0] = corners[0];
    dst[1] = corners[1];
    dst[2] = corners[2];
    dst[3] = corners[3];
    quad_count++;
    return true;
}

void QuadBatch::Flush()
{
    if (!quad_count || !vao_id) return;

    // Save current VAO binding — Flush() uses its own VAO but immediate
    // mode rendering (glBegin/glEnd) depends on the default VAO binding.
    GLint saved_vao = 0;
    safe::GetIntegerv(GL_VERTEX_ARRAY_BINDING, &saved_vao);

    int vert_count = quad_count * 4;
    safe::BindVertexArray(vao_id);
    safe::BindBuffer(GL_ARRAY_BUFFER, vbo_id);
    safe::BufferSubData(GL_ARRAY_BUFFER, 0, vert_count * sizeof(QuadVertex), staging);
    safe::DrawArrays(GL_QUADS, 0, vert_count);
    safe::BindVertexArray(0);
    safe::BindBuffer(GL_ARRAY_BUFFER, 0);

    // Restore previous VAO binding so immediate mode continues to work.
    safe::BindVertexArray(saved_vao);

    quad_count = 0;
}

void QuadBatch::Reset()
{
    quad_count = 0;
}
