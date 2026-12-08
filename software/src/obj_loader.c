#define _POSIX_C_SOURCE 200809L
#include "engine_abi.h"
#include "gl_functions.h"
#include "mesh.h"
#include "vector3d.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <ctype.h>
#include <GL/gl.h>
#include <math.h>

#define MAX_LINE 2048
/* A bounded triangle list shared by STL and OBJ; normals come from geometry. */
#define MAX_VERTICES 6000000u
typedef struct { float x, y, z; } Vec3f;

static int finite_vertex(Vec3f v) {
    return isfinite(v.x) && isfinite(v.y) && isfinite(v.z);
}

static int reserve_mesh(Mesh* m, size_t count) {
    float *positions = realloc(m->positions, count * 3 * sizeof(float));
    if (!positions) return 0;
    m->positions = positions;
    float *normals = realloc(m->normals, count * 3 * sizeof(float));
    if (!normals) return 0;
    m->normals = normals;
    uint32_t *indices = realloc(m->indices, count * sizeof(uint32_t));
    if (!indices) return 0;
    m->indices = indices;
    return 1;
}

static int append_triangle(Mesh* m, size_t* cap, const Vec3f v[3]) {
    for (int i = 0; i < 3; ++i) if (!finite_vertex(v[i])) return 0;
    Vec3 a = vec3_create((double)v[1].x - v[0].x, (double)v[1].y - v[0].y, (double)v[1].z - v[0].z);
    Vec3 b = vec3_create((double)v[2].x - v[0].x, (double)v[2].y - v[0].y, (double)v[2].z - v[0].z);
    Vec3 n = vec3_cross(a, b);
    double len = vec3_length(n);
    if (len == 0.0) return 1; /* Skip zero-area facets. */
    n = vec3_mul(n, 1.0 / len);
    if (m->vertex_count > MAX_VERTICES - 3) return 0;
    if (m->vertex_count + 3 > *cap) {
        *cap = *cap ? *cap * 2 : 3072;
        if (*cap > MAX_VERTICES) *cap = MAX_VERTICES;
        if (!reserve_mesh(m, *cap)) return 0;
    }
    for (int i = 0; i < 3; ++i) {
        size_t p = (size_t)m->vertex_count * 3;
        m->positions[p] = v[i].x; m->positions[p+1] = v[i].y; m->positions[p+2] = v[i].z;
        m->normals[p] = (float)n.x; m->normals[p+1] = (float)n.y; m->normals[p+2] = (float)n.z;
        m->indices[m->index_count++] = m->vertex_count++;
    }
    return 1;
}

Mesh* mesh_load_obj(const char* filename) {
    if (!filename) return NULL;
    DEFER_FILE(fp) = fopen(filename, "r");
    if (!fp) return NULL;
    Mesh* m = calloc(1, sizeof(*m));
    if (!m) return NULL;
    Vec3f* vertices = NULL;
    size_t count = 0, vcap = 0, mcap = 0;
    char line[MAX_LINE];
    while (fgets(line, sizeof(line), fp)) {
        if (strlen(line) == sizeof(line) - 1 && line[sizeof(line) - 2] != '\n') goto fail;
        char* p = line;
        while (isspace((unsigned char)*p)) ++p;
        if (*p == 'v' && isspace((unsigned char)p[1])) {
            Vec3f v;
            if (sscanf(p + 1, "%f %f %f", &v.x, &v.y, &v.z) != 3 || !finite_vertex(v)) goto fail;
            if (count == MAX_VERTICES) goto fail;
            if (count == vcap) {
                vcap = vcap ? vcap * 2 : 1024;
                if (vcap > MAX_VERTICES) vcap = MAX_VERTICES;
                Vec3f* next = realloc(vertices, vcap * sizeof(*vertices));
                if (!next) goto fail;
                vertices = next;
            }
            vertices[count++] = v;
        } else if (*p == 'f' && isspace((unsigned char)p[1])) {
            Vec3f triangle[3];
            size_t corners = 0;
            char* context;
            for (char* token = strtok_r(p + 1, " \t\r\n", &context); token && token[0] != '#';
                 token = strtok_r(NULL, " \t\r\n", &context)) {
                char* end;
                errno = 0;
                long index = strtol(token, &end, 10);
                if (errno || end == token || (*end && *end != '/') ||
                    !index || index > (long)count || index < -(long)count) goto fail;
                size_t i = (size_t)(index < 0 ? (long)count + index : index - 1);
                triangle[corners < 2 ? corners : 2] = vertices[i];
                if (++corners >= 3) {
                    if (!append_triangle(m, &mcap, triangle)) goto fail;
                    triangle[1] = triangle[2];
                }
            }
            if (corners < 3) goto fail;
        }
    }
    if (ferror(fp) || !m->index_count) goto fail;
    free(vertices);
    return m;
fail:
    free(vertices);
    mesh_destroy(m);
    return NULL;
}

static uint32_t read_u32(const unsigned char* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static float read_float(const unsigned char* p) {
    uint32_t bits = read_u32(p);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static int take_word(FILE* fp, const char* expected) {
    char word[32];
    return fscanf(fp, "%31s", word) == 1 && strcmp(word, expected) == 0;
}

static void skip_line(FILE* fp) {
    int c;
    while ((c = fgetc(fp)) != '\n' && c != EOF) {}
}

static int load_ascii_stl(FILE* fp, Mesh* m, size_t* cap) {
    if (!take_word(fp, "solid")) return 0;
    skip_line(fp);
    char word[32];
    Vec3f v[3];
    while (fscanf(fp, "%31s", word) == 1) {
        if (strcmp(word, "endsolid") == 0) return 1;
        if (strcmp(word, "facet") != 0 || !take_word(fp, "normal") ||
            fscanf(fp, "%*f %*f %*f %31s", word) != 1 || strcmp(word, "outer") != 0 ||
            !take_word(fp, "loop")) return 0;
        for (int i = 0; i < 3; ++i) {
            if (!take_word(fp, "vertex") || fscanf(fp, "%f %f %f", &v[i].x, &v[i].y, &v[i].z) != 3)
                return 0;
        }
        if (!take_word(fp, "endloop") || !take_word(fp, "endfacet") || !append_triangle(m, cap, v))
            return 0;
    }
    return 0;
}

static Mesh* mesh_load_stl(const char* filename) {
    DEFER_FILE(fp) = fopen(filename, "rb");
    if (!fp) return NULL;
    Mesh* m = calloc(1, sizeof(*m));
    if (!m) return NULL;
    size_t cap = 0;
    unsigned char header[84];
    if (fseek(fp, 0, SEEK_END) != 0) goto fail;
    long size = ftell(fp);
    if (size < 0 || fseek(fp, 0, SEEK_SET) != 0) goto fail;
    uint32_t faces = fread(header, 1, sizeof(header), fp) == sizeof(header) ? read_u32(header + 80) : 0;
    /* Binary STL can also start with "solid", so check the record count first. */
    if (faces && (uint64_t)size == 84 + (uint64_t)faces * 50) {
        if (faces > MAX_VERTICES / 3) goto fail;
        cap = (size_t)faces * 3;
        if (!reserve_mesh(m, cap)) goto fail;
        for (uint32_t i = 0; i < faces; ++i) {
            unsigned char record[50];
            if (fread(record, 1, sizeof(record), fp) != sizeof(record)) goto fail;
            Vec3f v[3];
            for (int j = 0; j < 3; ++j) {
                const unsigned char* p = record + 12 + j * 12;
                v[j] = (Vec3f){read_float(p), read_float(p + 4), read_float(p + 8)};
            }
            if (!append_triangle(m, &cap, v)) goto fail;
        }
    } else if (fseek(fp, 0, SEEK_SET) != 0 || !load_ascii_stl(fp, m, &cap)) goto fail;
    if (m->index_count) return m;
fail:
    mesh_destroy(m);
    return NULL;
}

/* One Mesh per "o" group, for models whose parts move independently (the Crown pistons).
 * Returns the group count (0 on failure); out[] and names[] hold up to max groups. */
int mesh_load_obj_groups(const char* filename, Mesh** out, char names[][32], int max) {
    DEFER_FILE(fp) = filename ? fopen(filename, "r") : NULL;
    if (!fp || max < 1) return 0;
    Vec3f* verts = NULL;
    size_t count = 0, vcap = 0, caps[256] = {0};
    int groups = 0, cur = -1;
    char line[MAX_LINE];
    if (max > 256) max = 256;
    while (fgets(line, sizeof(line), fp)) {
        char* p = line;
        while (isspace((unsigned char)*p)) ++p;
        if (p[0] == 'o' && isspace((unsigned char)p[1])) {
            if (groups == max) goto fail;
            out[groups] = calloc(1, sizeof(Mesh));
            if (!out[groups]) goto fail;
            if (sscanf(p + 1, "%31s", names[groups]) != 1) goto fail;
            cur = groups++;
        } else if (p[0] == 'v' && isspace((unsigned char)p[1])) {
            Vec3f v;
            if (sscanf(p + 1, "%f %f %f", &v.x, &v.y, &v.z) != 3 || !finite_vertex(v)) goto fail;
            if (count == vcap) {
                vcap = vcap ? vcap * 2 : 1024;
                Vec3f* next = realloc(verts, vcap * sizeof(*verts));
                if (!next) goto fail;
                verts = next;
            }
            verts[count++] = v;
        } else if (p[0] == 'f' && isspace((unsigned char)p[1]) && cur >= 0) {
            Vec3f tri[3];
            size_t corners = 0;
            char* ctx;
            for (char* t = strtok_r(p + 1, " \t\r\n", &ctx); t; t = strtok_r(NULL, " \t\r\n", &ctx)) {
                long idx = strtol(t, NULL, 10);
                if (idx < 1 || (size_t)idx > count) goto fail;
                tri[corners < 2 ? corners : 2] = verts[idx - 1];
                if (++corners >= 3) {
                    if (!append_triangle(out[cur], &caps[cur], tri)) goto fail;
                    tri[1] = tri[2];
                }
            }
        }
    }
    free(verts);
    return groups;
fail:
    free(verts);
    for (int i = 0; i < groups; ++i) mesh_destroy(out[i]);
    return 0;
}

Mesh* mesh_load_file(const char* filename) {
    const char* ext = filename ? strrchr(filename, '.') : NULL;
    if (!ext) return NULL;
    if (strcasecmp(ext, ".obj") == 0) return mesh_load_obj(filename);
    if (strcasecmp(ext, ".stl") == 0) return mesh_load_stl(filename);
    return NULL;
}

void mesh_destroy(Mesh* mesh) {
    if (!mesh) return;
    if (mesh->uploaded) {
        glDeleteVertexArrays(1, &mesh->vao);
        glDeleteBuffers(1, &mesh->vbo_pos);
        glDeleteBuffers(1, &mesh->vbo_nrm);
        glDeleteBuffers(1, &mesh->ebo);
    }
    free(mesh->positions);
    free(mesh->normals);
    free(mesh->indices);
    free(mesh);
}

void mesh_render(Mesh* mesh) {
    if (!mesh || mesh->index_count == 0) return;
    if (!mesh->uploaded) {
        glGenVertexArrays(1, &mesh->vao);
        glBindVertexArray(mesh->vao);

        glGenBuffers(1, &mesh->vbo_pos);
        glBindBuffer(GL_ARRAY_BUFFER, mesh->vbo_pos);
        glBufferData(GL_ARRAY_BUFFER, mesh->vertex_count * 3 * sizeof(float), mesh->positions, GL_STATIC_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, (void*)0);
        glEnableVertexAttribArray(0);

        glGenBuffers(1, &mesh->vbo_nrm);
        glBindBuffer(GL_ARRAY_BUFFER, mesh->vbo_nrm);
        glBufferData(GL_ARRAY_BUFFER, mesh->vertex_count * 3 * sizeof(float), mesh->normals, GL_STATIC_DRAW);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, (void*)0);
        glEnableVertexAttribArray(1);

        glGenBuffers(1, &mesh->ebo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh->ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, mesh->index_count * sizeof(uint32_t), mesh->indices, GL_STATIC_DRAW);

        glBindVertexArray(0);
        mesh->uploaded = 1;
    }
    glBindVertexArray(mesh->vao);
    glDrawElements(GL_TRIANGLES, mesh->index_count, GL_UNSIGNED_INT, (void*)0);
    glBindVertexArray(0);
}

uint32_t mesh_get_triangle_count(const Mesh* mesh) {
    return mesh ? (mesh->index_count / 3) : 0;
}
