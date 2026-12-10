#include "Anubis/AnubisShaders.hpp"
void Anubis::UploadByteMaps(GPUONLYByteMap** maps, uint8_t** data, Math::IVector3* sizes, int count) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    GLuint* textureIDs = new GLuint[count];
    glCreateTextures(GL_TEXTURE_3D, count, textureIDs);

    size_t totalSize = 0;

    for (int i = 0; i < count; i++) {
        maps[i]->size = sizes[i];
        maps[i]->textureID = textureIDs[i];

        glTextureStorage3D(textureIDs[i], 1, GL_R8UI, sizes[i].x, sizes[i].y, sizes[i].z);
        totalSize += (size_t)sizes[i].x * sizes[i].y * sizes[i].z;
    }

    GLuint pbo;
    glCreateBuffers(1, &pbo);
    glNamedBufferData(pbo, totalSize, nullptr, GL_STREAM_DRAW);

    uint8_t* mapped = (uint8_t*)glMapNamedBuffer(pbo, GL_WRITE_ONLY);

    size_t offset = 0;
    for (int i = 0; i < count; i++) {
        size_t dataSize = (size_t)sizes[i].x * sizes[i].y * sizes[i].z;
        memcpy(mapped + offset, data[i], dataSize);
        offset += dataSize;
    }

    glUnmapNamedBuffer(pbo);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pbo);

    offset = 0;
    for (int i = 0; i < count; i++) {
        glTextureSubImage3D(maps[i]->textureID, 0, 0, 0, 0,
            sizes[i].x, sizes[i].y, sizes[i].z,
            GL_RED_INTEGER, GL_UNSIGNED_BYTE, (void*)offset);

        offset += (size_t)sizes[i].x * sizes[i].y * sizes[i].z;
    }

    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glDeleteBuffers(1, &pbo);
    delete[] textureIDs;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
}
void Anubis::UploadShortMaps(GPUONLYShortMap** maps, uint16_t** data, Math::IVector3* sizes, int count) {
    GLuint* textureIDs = new GLuint[count];
    glCreateTextures(GL_TEXTURE_3D, count, textureIDs);

    size_t totalSize = 0;

    for (int i = 0; i < count; i++) {
        maps[i]->size = sizes[i];
        maps[i]->textureID = textureIDs[i];

        glTextureStorage3D(textureIDs[i], 1, GL_R16UI, sizes[i].x, sizes[i].y, sizes[i].z);
        totalSize += (size_t)sizes[i].x * sizes[i].y * sizes[i].z * sizeof(uint16_t);
    }

    GLuint pbo;
    glCreateBuffers(1, &pbo);
    glNamedBufferData(pbo, totalSize, nullptr, GL_STREAM_DRAW);

    uint8_t* mapped = (uint8_t*)glMapNamedBuffer(pbo, GL_WRITE_ONLY);

    size_t offset = 0;

    for (int i = 0; i < count; i++) {
        size_t dataSize = (size_t)sizes[i].x * sizes[i].y * sizes[i].z * sizeof(uint16_t);
        memcpy(mapped + offset, data[i], dataSize);
        offset += dataSize;
    }

    glUnmapNamedBuffer(pbo);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pbo);

    offset = 0;
    for (int i = 0; i < count; i++) {
        glTextureSubImage3D(maps[i]->textureID, 0, 0, 0, 0,
            sizes[i].x, sizes[i].y, sizes[i].z,
            GL_RED_INTEGER, GL_UNSIGNED_SHORT, (void*)offset);

        offset += (size_t)sizes[i].x * sizes[i].y * sizes[i].z * sizeof(uint16_t);
    }

    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glDeleteBuffers(1, &pbo);
    delete[] textureIDs;
}

Anubis::GpuTimer::GpuTimer() {
    glGenQueries(1, &queryStart);
    glGenQueries(1, &queryEnd);
}

Anubis::GpuTimer::~GpuTimer() {
    glDeleteQueries(1, &queryStart);
    glDeleteQueries(1, &queryEnd);
}

void Anubis::GpuTimer::Start() {
    glQueryCounter(queryStart, GL_TIMESTAMP);
}
double Anubis::GpuTimer::Stop() {
    glQueryCounter(queryEnd, GL_TIMESTAMP);

    GLuint64 startTime = 0, endTime = 0;
    GLint done = 0;

    while (!done) {
        glGetQueryObjectiv(queryEnd, GL_QUERY_RESULT_AVAILABLE, &done);
    }

    glGetQueryObjectui64v(queryStart, GL_QUERY_RESULT, &startTime);
    glGetQueryObjectui64v(queryEnd, GL_QUERY_RESULT, &endTime);

    return double(endTime - startTime) / 1e6; // ms
}

void Anubis::GPUONLYByteMap::Upload(uint8_t* data ) {
    uploaded = true;
    glCreateTextures(GL_TEXTURE_3D, 1, &textureID);
    glTextureStorage3D(textureID, 1, GL_R8UI, size.x, size.y, size.z);

    if (data) {
        glTextureSubImage3D(textureID, 0, 0, 0, 0,
            size.x, size.y, size.z,
            GL_RED_INTEGER, GL_UNSIGNED_BYTE, data);
    }
}
void Anubis::GPUONLYByteMap::ClearTexture(uint8_t value) {
    if (textureID == 0) return;

    glClearTexImage(textureID, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, &value);
}
void Anubis::GPUONLYByteMap::ChangePixel(int x, int y, int z, uint8_t value) {
    if (textureID == 0) {
        return;
    }

    if (x < 0 || y < 0 || z < 0 ||
        x >= size.x || y >= size.y || z >= size.z) {
        return;
    }
    glTextureSubImage3D(textureID, 0,
        x, y, z,
        1, 1, 1,
        GL_RED_INTEGER, GL_UNSIGNED_BYTE, &value);
}
void Anubis::GPUONLYByteMap::ReuploadContents(uint8_t* data) {
    if (textureID == 0) { Upload(data); return; }
    glTextureSubImage3D(textureID, 0, 0, 0, 0,
        size.x, size.y, size.z,
        GL_RED_INTEGER, GL_UNSIGNED_BYTE, data);
}
GLuint64 Anubis::GPUONLYByteMap::GetBindlessHandle(GLenum access) {
    if (textureID == 0) Upload();
    if (handle == 0) {
        handle = glGetImageHandleARB(textureID, 0, GL_TRUE, 0, GL_R8UI);
        glMakeImageHandleResidentARB(handle, access);
    }
    return handle;
}
void Anubis::GPUONLYByteMap::Delete() {
    uploaded = false;
    if (handle != 0) {
        glMakeImageHandleNonResidentARB(handle);
        handle = 0;
    }

    if (textureID != 0) {
        glDeleteTextures(1, &textureID);
        textureID = 0;
    }
}

void Anubis::GPUONLYShortMap::ChangePixel(int x, int y, int z, uint16_t value) {
    if (textureID == 0) {
        return;
    }

    if (x < 0 || y < 0 || z < 0 ||
        x >= size.x || y >= size.y || z >= size.z) {
        return;
    }
    glTextureSubImage3D(textureID, 0,
        x, y, z,
        1, 1, 1,
        GL_RED_INTEGER, GL_UNSIGNED_SHORT, &value);
}

void Anubis::GPUONLYShortMap::Upload(uint16_t* data) {
    if (textureID != 0) {
        if (handle != 0) {
            glMakeImageHandleNonResidentARB(handle);
            handle = 0;
        }
        glDeleteTextures(1, &textureID);
        textureID = 0;
    }
    glCreateTextures(GL_TEXTURE_3D, 1, &textureID);

    glTextureStorage3D(textureID, 1, GL_R16UI, size.x, size.y, size.z);

    if (data) {
        glTextureSubImage3D(textureID, 0, 0, 0, 0, size.x, size.y, size.z, GL_RED_INTEGER, GL_UNSIGNED_SHORT, data);
    }
}
void Anubis::GPUONLYShortMap::UpdateContents(uint16_t* data) {
    if (textureID == 0) {
        Upload(data);
        return;
    }
    glTextureSubImage3D(textureID, 0, 0, 0, 0, size.x, size.y, size.z, GL_RED_INTEGER, GL_UNSIGNED_SHORT, data);
}
GLuint64 Anubis::GPUONLYShortMap::GetBindlessHandle(GLenum access) {
    if (textureID == 0) {
        Upload();
    }
    if (handle == 0) {
        handle = glGetImageHandleARB(textureID, 0, GL_TRUE, 0, GL_R16UI);
        glMakeImageHandleResidentARB(handle, access);
    }

    return handle;
}
void Anubis::GPUONLYShortMap::ClearTexture(uint16_t value) {
    if (textureID == 0) return;

    glClearTexImage(textureID, 0, GL_RED_INTEGER, GL_UNSIGNED_SHORT, &value);
}
void Anubis::GPUONLYShortMap::Delete() {
    if (handle != 0) {
        glMakeImageHandleNonResidentARB(handle);
        handle = 0;
    }

    if (textureID != 0) {
        glDeleteTextures(1, &textureID);
        textureID = 0;
    }
}

uint8_t* Anubis::StagingBuffer::Acquire(size_t size) {
    if (fence) {
        while (glClientWaitSync(fence,GL_SYNC_FLUSH_COMMANDS_BIT, 1000000) == GL_TIMEOUT_EXPIRED) {}
        glDeleteSync(fence);
        fence = nullptr;
    }
    if (size > capacity) {
        if (buffer) glDeleteBuffers(1, &buffer);
        const GLbitfield flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
        glCreateBuffers(1, &buffer);
        glNamedBufferStorage(buffer, size, nullptr, flags);
        ptr = static_cast<uint8_t*>(glMapNamedBufferRange(buffer, 0, size, flags));
        capacity = size;
    }
    return ptr;
}