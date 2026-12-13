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

    struct StagingBuffer {
        GLuint buffer = 0;
        uint8_t* ptr = nullptr;
        size_t capacity = 0;
        GLsync fence = nullptr;
        uint8_t* Acquire(size_t size);
    };

    class GPUONLYShortMap {
    public:
        Math::IVector3 size{};
        GLuint textureID = 0;
        GLuint64 handle = 0;

        inline void Clear(Math::IVector3 s) {
            size = s;
        }
        void ChangePixel(int x, int y, int z, uint16_t value);
        void Upload(uint16_t* data = nullptr);
        void UpdateContents(uint16_t* data);
        GLuint64 GetBindlessHandle(GLenum access = GL_READ_WRITE);
        void ClearTexture(uint16_t value = 0);
        void Delete();
    };
    class GPUONLYByteMap {
    public:
        bool uploaded = false;
        Math::IVector3 size{};
        GLuint textureID = 0;
        GLuint64 handle = 0;
        GLuint pboID = 0;

        inline void Clear(Math::IVector3 s) { size = s; }
        void Upload(uint8_t* data = nullptr);
        void ClearTexture(uint8_t value = 0);
        void ChangePixel(int x, int y, int z, uint8_t value);
        void ReuploadContents(uint8_t* data);
        GLuint64 GetBindlessHandle(GLenum access = GL_READ_WRITE);
        void Delete();
    };
    void UploadByteMaps(GPUONLYByteMap** maps, uint8_t** data, Math::IVector3* sizes, int count);
    void UploadShortMaps(GPUONLYShortMap** maps, uint16_t** data, Math::IVector3* sizes, int count);
    class Shader {
    public:
        GLuint programID;
    };
    class ComputeShader {
    private:
        unsigned int maxSSBOs;      
        std::string LoadFile(const char* filePath) {
            std::ifstream file(filePath, std::ios::in | std::ios::binary);
            std::stringstream buffer;
            buffer << file.rdbuf();
            return buffer.str();
        }


    public:
        std::vector<GLuint> ssboIds;  // Stores SSBO IDs
        GLuint programID;
        ComputeShader() : programID(0), maxSSBOs(50) {
            ssboIds.resize(maxSSBOs, 0);
            ssboIds.resize(maxSSBOs, 0);
        }

        void CheckLinkErrors();
        void CheckCompileErrors(GLuint shaderID);
        void SetByteMap(GPUONLYByteMap byteMap, int spot, const char* name);
        void UnsetByteMap(int spot);
        void Setup(const std::string& path);
        GLuint BindSSBO(int bufferIndex, void* ssboData, size_t size);
        void DeleteSSBO(int bufferIndex);
        void UpdateSSBO(int bufferIndex, void* ssboData, size_t size);
        void Use(int workgroupCountX, int workgroupCountY, int workgroupCountZ);
        void SetVector2(Math::Vector2 vec, const char* name);
        void SetVector3(Math::Vector3 vec, const char* name);
        void SetVector4(Math::Vector4 vec, const char* name);
        void SetInt(int integer, const char* name);
        void SetIntArray(const int* integers, int count, const char* name);
        void SetUVec2Array(const GLuint64* handles, int count, const char* name);
        void SetIntAt(int value, const char* name, int index);
        void SetUVec2Handle(GLuint64 handle, const char* name);
        void SetUVec2HandleAt(GLuint64 handle, const char* name, int index);
        void SetUVec2(GLuint64 handle, const char* name);
        void SetMatrix(Math::Matrix matrix, const char* name);
        void SetFloatArray(const float* integers, int count, const char* name);
        void SetFloat(float floatunit, const char* name);
        void SetVector2Array(Math::Vector2* array, size_t count, const char* name);
        void SetIVector3Array(Math::IVector3* array, int count, const char* name);
        void SetVector3Array(Math::Vector3* array, int count, const char* name);
        void SetUIntArray(const unsigned int* uintegers, int count, const char* name);
        void SetVector4Array(const Math::Vector4* array, int count, const char* name);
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
        void Setup(const char* vertex, const char* fragment);
    public:
        std::vector<void*> ssboPointers;
        unsigned int shaderId;
        void CompileShaderFromSource(const char* fragment, const char* vertex);
        void CreateSSBO(int bufferIndex, size_t size);
        void ResizeSSBO(int bufferIndex, size_t newSize);
		void ResizePersistentSSBO(int bufferIndex, size_t newSize);
        void CreatePersistentSSBO(int bufferIndex, size_t size);
        void DeleteSSBO(int bufferIndex);
        void UpdateSSBO(int bufferIndex, const void* data, size_t size, size_t startPoint = 0);
        void SetVector2(Math::Vector2 vec, const char* name);
        void SetVector3(Math::Vector3 vec, const char* name);
        void SetMatrix(Math::Matrix matrix, const char* name,bool mat = GL_FALSE);
        void SetVector4(Math::Vector4 vec, const char* name);
        void SetUVec2(GLuint64 handle, const char* name);
        void SetInt(int integer, const char* name);
        void SetUInt(unsigned int uinteger, const char* name);
        void SetFloat(float floatunit, const char* name);
        void SetVector2Array(Math::Vector2* array, size_t count, const char* name);
        void SetVector3Array(Math::Vector3* array, int count, const char* name);
        void SetVector4Array(Math::Vector4* array, int count, const char* name);
        void LoadFromFile(const char* fragment, const char* vertex);
        void SetIntArray(const int* integers, int count, const char* name);
        void SetUIntArray(const unsigned int* uintegers, int count, const char* name);
        void SetFloatArray(const float* integers, int count, const char* name);
        void Use();
    };
    void SwitchShaderStage(GLint programID);
    
    struct GpuTimer {
        GLuint queryStart, queryEnd;
        GpuTimer();
        ~GpuTimer();
        void Start();
        double Stop();
    };
}