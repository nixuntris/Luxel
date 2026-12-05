#pragma once
#include "AnubisMath.hpp"
#include "glad/glad.h"
#include "vector"
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <chrono>
#include <unordered_map>
namespace Anubis {
    struct Color {
        uint8_t r;
        uint8_t g;
        uint8_t b;
        uint8_t a;
    };
    class GPUONLYShortMap {
    public:
        Math::IVector3 size{};
        GLuint textureID = 0;
        GLuint64 handle = 0;

        inline void Clear(Math::IVector3 s) {
            size = s;
        }
        inline void ChangePixel(int x, int y, int z, uint16_t value) {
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

        inline void Upload(uint16_t* data = nullptr) {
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
                glTextureSubImage3D(textureID,0,0, 0, 0,size.x, size.y, size.z,GL_RED_INTEGER,GL_UNSIGNED_SHORT,data);
            }
        }
        inline void UpdateContents(uint16_t* data) {
            if (textureID == 0) {
                Upload(data);
                return;
            }
            glTextureSubImage3D(textureID,0,0, 0, 0,size.x, size.y, size.z,GL_RED_INTEGER,GL_UNSIGNED_SHORT,data);
        }
        inline GLuint64 GetBindlessHandle(GLenum access = GL_READ_WRITE) {
            if (textureID == 0) {
                Upload();
            }
            if (handle == 0) {
                handle = glGetImageHandleARB(textureID,0, GL_TRUE, 0, GL_R16UI );
                glMakeImageHandleResidentARB(handle, access);
            }

            return handle;
        }
        inline void ClearTexture(uint16_t value = 0) {
            if (textureID == 0) return;

            glClearTexImage(textureID, 0, GL_RED_INTEGER, GL_UNSIGNED_SHORT, &value);
        }
        inline void Delete() {
            if (handle != 0) {
                glMakeImageHandleNonResidentARB(handle);
                handle = 0;
            }

            if (textureID != 0) {
                glDeleteTextures(1, &textureID);
                textureID = 0;
            }
        }
    };
    class GPUONLYByteMap {
    public:
        bool uploaded = false;
        Math::IVector3 size{};
        GLuint textureID = 0;
        GLuint64 handle = 0;
        GLuint pboID = 0;

        inline void Clear(Math::IVector3 s) {
            size = s;
        }
        inline void Upload(uint8_t* data = nullptr) {
            uploaded = true;
            glCreateTextures(GL_TEXTURE_3D, 1, &textureID);
            glTextureStorage3D(textureID, 1, GL_R8UI, size.x, size.y, size.z);

            if (data) {
                glTextureSubImage3D(textureID, 0, 0, 0, 0,
                    size.x, size.y, size.z,
                    GL_RED_INTEGER, GL_UNSIGNED_BYTE, data);
            }
        }
        inline void ClearTexture(uint8_t value = 0) {
            if (textureID == 0) return;

            glClearTexImage(textureID, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, &value);
        }
        inline void ChangePixel(int x, int y, int z, uint8_t value) {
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
        inline void ReuploadContents(uint8_t* data) {
            if (textureID == 0) { Upload(data); return; }
            glTextureSubImage3D(textureID, 0, 0, 0, 0,
                size.x, size.y, size.z,
                GL_RED_INTEGER, GL_UNSIGNED_BYTE, data);
        }
        inline GLuint64 GetBindlessHandle(GLenum access = GL_READ_WRITE) {
            if (textureID == 0) Upload();
            if (handle == 0) {
                handle = glGetImageHandleARB(textureID, 0, GL_TRUE, 0, GL_R8UI);
                glMakeImageHandleResidentARB(handle, access);
            }
            return handle;
        }
        inline void Delete() {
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
    };
    inline void UploadByteMaps(GPUONLYByteMap** maps, uint8_t** data, Math::IVector3* sizes, int count) {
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
    inline void UploadShortMaps(GPUONLYShortMap** maps, uint16_t** data, Math::IVector3* sizes, int count) {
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
    class Shader {
    public:
        GLuint programID;
    };
    class ComputeShader : public Shader {
    private:
        unsigned int maxSSBOs;      
        std::string LoadFile(const char* filePath) {
            std::ifstream file(filePath, std::ios::in | std::ios::binary);
            std::stringstream buffer;
            buffer << file.rdbuf();
            return buffer.str();
        }

        void CheckLinkErrors() {
            GLint success;
            glGetProgramiv(programID, GL_LINK_STATUS, &success);
            if (!success) {
                char infoLog[512];
                glGetProgramInfoLog(programID, 512, nullptr, infoLog);
                std::cerr << "Error: Compute shader program link failed\n" << infoLog << "\n";
            }
        }
        void CheckCompileErrors(GLuint shaderID) {
            GLint success;
            glGetShaderiv(shaderID, GL_COMPILE_STATUS, &success);
            if (!success) {
                char infoLog[512];
                glGetShaderInfoLog(shaderID, 512, nullptr, infoLog);
                std::cerr << "Error: Shader compilation failed\n" << infoLog << "\n";
                CheckLinkErrors();
            }
        }

    public:
        std::vector<GLuint> ssboIds;  // Stores SSBO IDs
        GLuint programID;
        ComputeShader() : programID(0), maxSSBOs(50) {
            ssboIds.resize(maxSSBOs, 0);
            ssboIds.resize(maxSSBOs, 0);
        }

        void SetByteMap(GPUONLYByteMap byteMap, int spot, const char* name) {
            glBindImageTexture(spot, byteMap.textureID, 0, GL_TRUE, 0, GL_READ_WRITE, GL_R8UI);
            
            glActiveTexture(GL_TEXTURE0 + spot);  // This is not necessary for image binding, but needed for regular texture sampling.
        }
        void UnsetByteMap(int spot) {
            glBindTexture(GL_TEXTURE_3D, 0);
            glBindImageTexture(spot, 0, 0, GL_FALSE, 0, GL_READ_WRITE, GL_R8);
        }
        void Setup(const std::string& path) {
            std::string sourceCode = LoadFile(path.c_str());
            const char* contents = sourceCode.c_str();

            GLuint computeShader = glCreateShader(GL_COMPUTE_SHADER);
            glShaderSource(computeShader, 1, &contents, nullptr);
            glCompileShader(computeShader);
            CheckCompileErrors(computeShader);

            programID = glCreateProgram();
            glAttachShader(programID, computeShader);
            glLinkProgram(programID);
            CheckLinkErrors();

            glDeleteShader(computeShader);
        }

        GLuint BindSSBO(int bufferIndex, void* ssboData, size_t size) {
            GLuint id = 0;
            std::cout << bufferIndex << " " << maxSSBOs << "\n";
            if (bufferIndex >= maxSSBOs) {
                std::cerr << "Error: Buffer index out of range\n";
                return id;
            }

            if (ssboIds[bufferIndex] == 0) {
                glGenBuffers(1, &ssboIds[bufferIndex]);
                id = ssboIds[bufferIndex];
            }

            glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssboIds[bufferIndex]);
            glBufferData(GL_SHADER_STORAGE_BUFFER, size, ssboData, GL_STATIC_READ);
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, bufferIndex, ssboIds[bufferIndex]);
            return id;
        }
        void DeleteSSBO(int bufferIndex) {
            if (bufferIndex < 0 || bufferIndex >= maxSSBOs) return;

            if (ssboIds[bufferIndex] != 0) {
                std::cout << "Deleting SSBO " << ssboIds[bufferIndex] << " at index " << bufferIndex << "\n";
                glDeleteBuffers(1, &ssboIds[bufferIndex]);
                ssboIds[bufferIndex] = 0;  // mark as deleted
                std::cout << "ssboIds[" << bufferIndex << "] is now " << ssboIds[bufferIndex] << "\n"; // check it sets to 0
            }
            else {
                std::cout << "SSBO at index " << bufferIndex << " already 0, skipping delete\n";
            }
        }
        void UpdateSSBO(int bufferIndex, void* ssboData, size_t size) {
            if (bufferIndex >= maxSSBOs || ssboIds[bufferIndex] == 0) {
                std::cerr << "Error: Invalid SSBO index or SSBO not created\n";
                return;
            }

            glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssboIds[bufferIndex]);

            void* ptr = glMapBufferRange(
                GL_SHADER_STORAGE_BUFFER, 0, size,
                GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_RANGE_BIT | GL_MAP_UNSYNCHRONIZED_BIT
            );

            if (ptr) {
                memcpy(ptr, ssboData, size);
                glUnmapBuffer(GL_SHADER_STORAGE_BUFFER);
            }
            else {
                std::cerr << "Error: Failed to map SSBO\n";
            }
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, bufferIndex, ssboIds[bufferIndex]);
        }

        void Use(int workgroupCountX, int workgroupCountY, int workgroupCountZ) {
            glDispatchCompute(workgroupCountX, workgroupCountY, workgroupCountZ);
            glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT);
        }

        void SetVector2(Math::Vector2 vec, const char* name) {
            GLint vec2Location = glGetUniformLocation(programID, name);
            glUniform2f(vec2Location, vec.x, vec.y);
        }
        void SetVector3(Math::Vector3 vec, const char* name) {
            GLint vec3Location = glGetUniformLocation(programID, name);
            glUniform3f(vec3Location, vec.x, vec.y, vec.z);
        }
        void SetVector4(Math::Vector4 vec, const char* name) {
            GLint vec4Location = glGetUniformLocation(programID, name);
            glUniform4f(vec4Location, vec.x, vec.y, vec.z, vec.w);
        }
        void SetInt(int integer, const char* name) {
            GLint intLocation = glGetUniformLocation(programID, name);

            glUniform1i(intLocation, integer);
        }
        void SetIntArray(const int* integers, int count, const char* name) {
            GLint intLocation = glGetUniformLocation(programID, name);
            glUniform1iv(intLocation, count, integers);
        }
        void SetUVec2Array(const GLuint64* handles, int count, const char* name) {
            GLint loc = glGetUniformLocation(programID, name);

            for (int i = 0; i < count; ++i) {
                GLuint low = static_cast<GLuint>(handles[i] & 0xFFFFFFFF);
                GLuint high = static_cast<GLuint>(handles[i] >> 32);

                glUniform2ui(loc + i, low, high);
            }
        }
        void SetIntAt(int value, const char* name, int index) {
            GLint loc = glGetUniformLocation(programID, name);
            if (loc != -1) {
                glUniform1i(loc + index, value);
            }
        }
        void SetUVec2Handle(GLuint64 handle, const char* name) {
            GLint loc = glGetUniformLocation(programID, name);
            if (loc != -1) {
                glUniform2ui(loc,
                    static_cast<GLuint>(handle & 0xFFFFFFFF),
                    static_cast<GLuint>(handle >> 32));
            }
        }
        void SetUVec2HandleAt(GLuint64 handle, const char* name, int index) {
            GLint loc = glGetUniformLocation(programID, name);
            if (loc != -1) {
                GLuint low = static_cast<GLuint>(handle & 0xFFFFFFFF);
                GLuint high = static_cast<GLuint>(handle >> 32);
                glUniform2ui(loc + index, low, high);
            }
        }
        void SetUVec2(GLuint64 handle, const char* name) {
            GLuint low = static_cast<GLuint>(handle & 0xFFFFFFFF);
            GLuint high = static_cast<GLuint>(handle >> 32);

            GLint loc = glGetUniformLocation(programID, name);
            glUniform2ui(loc, low, high);
        }
        void SetMatrix(Math::Matrix matrix, const char* name)
        {
            GLint matrixLocation = glGetUniformLocation(programID, name);
            if (matrixLocation != -1)
            {
                glUniformMatrix4fv(
                    matrixLocation,
                    1,
                    GL_FALSE,
                    &matrix.m0
                );
            }
        }
        void SetFloatArray(const float* integers, int count, const char* name) {
            GLint intLocation = glGetUniformLocation(programID, name);
            glUniform1fv(intLocation, count, integers);
        }
        void SetFloat(float floatunit, const char* name) {
            GLint intLocation = glGetUniformLocation(programID, name);

            glUniform1f(intLocation, floatunit);
        }
        void SetVector2Array(Math::Vector2* array, size_t count, const char* name) {
            GLint location = glGetUniformLocation(programID, name);
            GLfloat* flatArray = new GLfloat[count * 2];
            for (size_t i = 0; i < count; ++i) {
                flatArray[i * 2] = array[i].x;
                flatArray[i * 2 + 1] = array[i].y;
            }

            glUniform2fv(location, count, flatArray);

            delete[] flatArray;

        }
        void SetIVector3Array(Math::IVector3* array, int count, const char* name) {
            GLint location = glGetUniformLocation(programID, name);
            GLint* flatArray = new GLint[count * 3];
            for (size_t i = 0; i < count; ++i) {
                flatArray[i * 3] = array[i].x;
                flatArray[i * 3 + 1] = array[i].y;
                flatArray[i * 3 + 2] = array[i].z;
            }

            glUniform3iv(location, count, flatArray);

            delete[] flatArray;
        }
        void SetVector3Array(Math::Vector3* array, int count, const char* name) {
            GLint location = glGetUniformLocation(programID, name);
            GLfloat* flatArray = new GLfloat[count * 3];
            for (size_t i = 0; i < count; ++i) {
                flatArray[i * 3] = array[i].x;
                flatArray[i * 3 + 1] = array[i].y;
                flatArray[i * 3 + 2] = array[i].z;
            }

            glUniform3fv(location, count, flatArray);

            delete[] flatArray;
        }
        void SetUIntArray(const unsigned int* uintegers, int count, const char* name) {
            GLint uintLocation = glGetUniformLocation(programID, name);
            glUniform1uiv(uintLocation, count, uintegers);
        }
        void SetVector4Array(Math::Vector4* array, int count, const char* name) {
            GLint location = glGetUniformLocation(programID, name);
            GLfloat* flatArray = new GLfloat[count * 4];
            for (size_t i = 0; i < count; ++i) {
                flatArray[i * 4] = array[i].x;
                flatArray[i * 4 + 1] = array[i].y;
                flatArray[i * 4 + 2] = array[i].z;
                flatArray[i * 4 + 3] = array[i].w;
            }

            glUniform4fv(location, count, flatArray);

            delete[] flatArray;
        }
    };
    class DisplayShader : Shader {
    public:
        std::vector<GLuint> ssboIds;
        std::vector<bool> inUsessbo;
    private:
        std::string LoadFile(const char* filePath) {
            std::ifstream file(filePath, std::ios::in | std::ios::binary);
            std::stringstream buffer;
            buffer << file.rdbuf();
            return buffer.str();
        }
        void Setup(const char* vertex, const char* fragment) {
            inUsessbo.resize(30, false);
            ssboIds.resize(30, 0);
            ssboPointers.resize(30);
            std::cout << "Display shader report: Creating vertex shader \n";

            unsigned int vertexShader = glCreateShader(GL_VERTEX_SHADER);
            glShaderSource(vertexShader, 1, &vertex, nullptr);  // Correct shader source

            glCompileShader(vertexShader);
            int success;
            glGetShaderiv(vertexShader, GL_COMPILE_STATUS, &success);
            if (!success) {
                int logLength;
                glGetShaderiv(vertexShader, GL_INFO_LOG_LENGTH, &logLength);
                char* infoLog = new char[logLength];
                glGetShaderInfoLog(vertexShader, logLength, nullptr, infoLog);
                std::cerr << "Display shader report: Vertex Shader Compilation Failed\n" << infoLog << std::endl;
                delete[] infoLog;
                return; // Stop execution if there's a compilation error
            }

            std::cout << "Display shader report: Creating fragment shader \n";

            unsigned int fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
            glShaderSource(fragmentShader, 1, &fragment, nullptr);  // Correct shader source

            glCompileShader(fragmentShader);

            // Check for fragment shader compilation errors
            glGetShaderiv(fragmentShader, GL_COMPILE_STATUS, &success);
            if (!success) {
                int logLength;
                glGetShaderiv(fragmentShader, GL_INFO_LOG_LENGTH, &logLength);
                char* infoLog = new char[logLength];
                glGetShaderInfoLog(fragmentShader, logLength, nullptr, infoLog);
                std::cerr << "Display shader report: Fragment Shader Compilation Failed\n" << infoLog << std::endl;
                delete[] infoLog;
                return; // Stop execution if there's a compilation error
            }

            std::cout << "Display shader report: Creating complete shader pipeline \n";

            shaderId = glCreateProgram();
            glAttachShader(shaderId, vertexShader);
            glAttachShader(shaderId, fragmentShader);
            glLinkProgram(shaderId);

            // Check for program linking errors
            glGetProgramiv(shaderId, GL_LINK_STATUS, &success);
            if (!success) {
                int logLength;
                glGetProgramiv(shaderId, GL_INFO_LOG_LENGTH, &logLength);
                char* infoLog = new char[logLength];
                glGetProgramInfoLog(shaderId, logLength, nullptr, infoLog);
                std::cerr << "Display shader report: Shader Program Linking Failed\n" << infoLog << std::endl;
                delete[] infoLog;
                return; // Stop execution if linking fails
            }

            GLenum err;
            while ((err = glGetError()) != GL_NO_ERROR) {
                std::cerr << "OpenGL ERROR: " << err << std::endl;
            }

            std::cout << "Display shader report: Deleting shaders \n";
            glDeleteShader(vertexShader);
            glDeleteShader(fragmentShader);
        }


    public:
        std::vector<void*> ssboPointers;
        unsigned int shaderId;
        void CompileShaderFromSource(const char* fragment, const char* vertex) {
            Setup(vertex, fragment);
        };

        void CreateSSBO(int bufferIndex, size_t size)
        {
            GLint maxBindings = 0;
            GLint maxBlockSize = 0;

            glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS, &maxBindings);
            glGetIntegerv(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &maxBlockSize);
            if (bufferIndex < 0 || bufferIndex >= maxBindings)
            {
                std::cerr << "SSBO ERROR: bufferIndex " << bufferIndex
                    << " exceeds max bindings (" << maxBindings << ")\n";
                return;
            }
            if (size <= 0 || size > (size_t)maxBlockSize)
            {
                std::cerr << "SSBO ERROR: size " << size
                    << " invalid or exceeds max block size (" << maxBlockSize << ")\n";
                return;
            }
            if (bufferIndex >= ssboIds.size() || bufferIndex >= inUsessbo.size())
            {
                std::cerr << "SSBO ERROR: bufferIndex out of bounds for internal arrays\n";
                return;
            }
            GLuint id = 0;
            glGenBuffers(1, &id);

            if (id == 0)
            {
                std::cerr << "SSBO ERROR: glGenBuffers failed\n";
                return;
            }

            ssboIds[bufferIndex] = id;

            glBindBuffer(GL_SHADER_STORAGE_BUFFER, id);

            glBufferData(
                GL_SHADER_STORAGE_BUFFER,
                size,
                nullptr,
                GL_DYNAMIC_DRAW
            );
            GLenum err = glGetError();
            if (err != GL_NO_ERROR)
            {
                std::cerr << "SSBO ERROR: glBufferData failed (error " << err << ")"<<" "<<bufferIndex << "\n";
                glDeleteBuffers(1, &id);
                return;
            }
            glBindBufferBase(
                GL_SHADER_STORAGE_BUFFER,
                bufferIndex,
                id
            );

            err = glGetError();
            if (err != GL_NO_ERROR)
            {
                std::cerr << "SSBO ERROR: glBindBufferBase failed (error " << err << ")\n";
                glDeleteBuffers(1, &id);
                return;
            }

            inUsessbo[bufferIndex] = true;

            glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        }
        void CreatePersistentSSBO(int bufferIndex, size_t size)
        {
            GLint maxBindings = 0;
            glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS, &maxBindings);
            if (bufferIndex < 0 || bufferIndex >= maxBindings) return;
            if (bufferIndex >= ssboIds.size() || bufferIndex >= inUsessbo.size()) return;

            GLuint id = 0;
            glGenBuffers(1, &id);
            if (id == 0) return;

            ssboIds[bufferIndex] = id;
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, id);
            glBufferStorage(
                GL_SHADER_STORAGE_BUFFER,
                size,
                nullptr,
                GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT
            );

            void* ptr = glMapBufferRange(
                GL_SHADER_STORAGE_BUFFER,
                0, size,
                GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT
            );
            ssboPointers[bufferIndex] = ptr;

            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, bufferIndex, id);
            inUsessbo[bufferIndex] = true;
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        }
        void DeleteSSBO(int bufferIndex)
        {
            if (bufferIndex < 0
                || bufferIndex >= (int)ssboIds.size()
                || bufferIndex >= (int)inUsessbo.size()
                || bufferIndex >= (int)ssboPointers.size())
            {
                std::cerr << "SSBO ERROR: bufferIndex out of bounds\n";
                return;
            }

            GLuint id = ssboIds[bufferIndex];
            if (id == 0)
                return;
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, bufferIndex, 0);

            GLint curGeneric = 0;
            glGetIntegerv(GL_SHADER_STORAGE_BUFFER_BINDING, &curGeneric);
            if ((GLuint)curGeneric == id)
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

            if (ssboPointers[bufferIndex] != nullptr)
            {
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, id);
                if (!glUnmapBuffer(GL_SHADER_STORAGE_BUFFER))
                {
                    std::cerr << "SSBO WARN: glUnmapBuffer returned GL_FALSE for idx "
                        << bufferIndex << "\n";
                }
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
                ssboPointers[bufferIndex] = nullptr;
            }

            glDeleteBuffers(1, &id);

            ssboIds[bufferIndex] = 0;
            inUsessbo[bufferIndex] = false;
            GLenum err;
            while ((err = glGetError()) != GL_NO_ERROR)
            {
                std::cerr << "SSBO WARN: GL error during DeleteSSBO idx " << bufferIndex << ": " << err << "\n";
            }
        }
        void UpdateSSBO(int bufferIndex, const void* data, size_t size, size_t startPoint=0)
        {
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssboIds[bufferIndex]);

            glBufferSubData(
                GL_SHADER_STORAGE_BUFFER,
                startPoint,
                size,
                data
            );
        }
        void SetVector2(Math::Vector2 vec, const char* name) {
            GLint vec2Location = glGetUniformLocation(shaderId, name);
            glUniform2f(vec2Location, vec.x, vec.y);
        }
        void SetVector3(Math::Vector3 vec, const char* name) {
            GLint vec3Location = glGetUniformLocation(shaderId, name);
            glUniform3f(vec3Location, vec.x, vec.y, vec.z);
        }
        void SetMatrix(Math::Matrix matrix, const char* name)
        {
            GLint matrixLocation = glGetUniformLocation(shaderId, name);
            if (matrixLocation != -1)
            {
                glUniformMatrix4fv(
                    matrixLocation,
                    1,
                    GL_FALSE,
                    &matrix.m0
                );
            }
        }

        void SetVector4(Math::Vector4 vec, const char* name) {
            GLint vec4Location = glGetUniformLocation(shaderId, name);
            glUniform4f(vec4Location, vec.x, vec.y, vec.z, vec.w);
        }

        void SetUVec2(GLuint64 handle, const char* name) {
            GLuint low = static_cast<GLuint>(handle & 0xFFFFFFFF);
            GLuint high = static_cast<GLuint>(handle >> 32);

            GLint loc = glGetUniformLocation(shaderId, name);
            glUniform2ui(loc, low, high);
        }
        void SetInt(int integer, const char* name) {
            GLint intLocation = glGetUniformLocation(shaderId, name);
            glUniform1i(intLocation, integer);
        }
        void SetUInt(unsigned int uinteger, const char* name) {
            GLint uintLocation = glGetUniformLocation(shaderId, name);
            glUniform1ui(uintLocation, uinteger);
        }
        void SetFloat(float floatunit, const char* name) {
            GLint intLocation = glGetUniformLocation(shaderId, name);
            glUniform1f(intLocation, floatunit);
        }
        void SetVector2Array(Math::Vector2* array, size_t count, const char* name) {
            GLint location = glGetUniformLocation(shaderId, name);
            GLfloat* flatArray = new GLfloat[count * 2];
            for (size_t i = 0; i < count; ++i) {
                flatArray[i * 2] = array[i].x;
                flatArray[i * 2 + 1] = array[i].y;
            }

            glUniform2fv(location, count, flatArray);

            delete[] flatArray;

        }
        void SetVector3Array(Math::Vector3* array, int count, const char* name) {
            GLint location = glGetUniformLocation(shaderId, name);
            GLfloat* flatArray = new GLfloat[count * 3];
            for (size_t i = 0; i < count; ++i) {
                flatArray[i * 3] = array[i].x;
                flatArray[i * 3 + 1] = array[i].y;
                flatArray[i * 3 + 2] = array[i].z;
            }

            glUniform3fv(location, count, flatArray);

            delete[] flatArray;
        }
        void SetVector4Array(Math::Vector4* array, int count, const char* name) {
            GLint location = glGetUniformLocation(shaderId, name);
            GLfloat* flatArray = new GLfloat[count * 4];
            for (size_t i = 0; i < count; ++i) {
                flatArray[i * 4] = array[i].x;
                flatArray[i * 4 + 1] = array[i].y;
                flatArray[i * 4 + 2] = array[i].z;
                flatArray[i * 4 + 3] = array[i].w;
            }

            glUniform4fv(location, count, flatArray);

            delete[] flatArray;
        }
        void LoadFromFile(const char* fragment, const char* vertex) {
            std::string fragmentShaderCode = LoadFile(fragment);
            std::string vertexShaderCode = LoadFile(vertex);

            const char* vertexShaderSource = vertexShaderCode.c_str();
            const char* fragmentShaderSource = fragmentShaderCode.c_str();
            Setup(vertexShaderSource, fragmentShaderSource);
        }
        void SetIntArray(const int* integers, int count, const char* name) {
            GLint intLocation = glGetUniformLocation(shaderId, name);
            glUniform1iv(intLocation, count, integers);
        }
        void SetUIntArray(const unsigned int* uintegers, int count, const char* name) {
            GLint uintLocation = glGetUniformLocation(shaderId, name);
            glUniform1uiv(uintLocation, count, uintegers);
        }
        void SetFloatArray(const float* integers, int count, const char* name) {
            GLint intLocation = glGetUniformLocation(shaderId, name);
            glUniform1fv(intLocation, count, integers);
        }
        void Use() {
            glUseProgram(shaderId);
        }
    };
    void SwitchShaderStage(GLint programID)
    {
        glUseProgram(programID);
    }
    struct GpuTimer {
        GLuint queryStart, queryEnd;

        GpuTimer() {
            glGenQueries(1, &queryStart);
            glGenQueries(1, &queryEnd);
        }

        ~GpuTimer() {
            glDeleteQueries(1, &queryStart);
            glDeleteQueries(1, &queryEnd);
        }

        inline void Start() {
            glQueryCounter(queryStart, GL_TIMESTAMP);
        }
        inline double Stop() {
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
    };
}