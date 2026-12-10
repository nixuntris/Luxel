#include "Anubis/AnubisShaders.hpp"

void Anubis::ComputeShader::CheckLinkErrors() {
    GLint success;
    glGetProgramiv(programID, GL_LINK_STATUS, &success);
    if (!success) {
        char infoLog[512];
        glGetProgramInfoLog(programID, 512, nullptr, infoLog);
        std::cerr << "Error: Compute shader program link failed\n" << infoLog << "\n";
    }
}
void Anubis::ComputeShader::CheckCompileErrors(GLuint shaderID) {
    GLint success;
    glGetShaderiv(shaderID, GL_COMPILE_STATUS, &success);
    if (!success) {
        char infoLog[512];
        glGetShaderInfoLog(shaderID, 512, nullptr, infoLog);
        std::cerr << "Error: Shader compilation failed\n" << infoLog << "\n";
        CheckLinkErrors();
    }
}
void Anubis::ComputeShader::SetByteMap(GPUONLYByteMap byteMap, int spot, const char* name) {
    glBindImageTexture(spot, byteMap.textureID, 0, GL_TRUE, 0, GL_READ_WRITE, GL_R8UI);

    glActiveTexture(GL_TEXTURE0 + spot);  // This is not necessary for image binding, but needed for regular texture sampling.
}
void Anubis::ComputeShader::UnsetByteMap(int spot) {
    glBindTexture(GL_TEXTURE_3D, 0);
    glBindImageTexture(spot, 0, 0, GL_FALSE, 0, GL_READ_WRITE, GL_R8);
}
void Anubis::ComputeShader::Setup(const std::string& path) {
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

GLuint Anubis::ComputeShader::BindSSBO(int bufferIndex, void* ssboData, size_t size) {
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
void Anubis::ComputeShader::DeleteSSBO(int bufferIndex) {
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
void Anubis::ComputeShader::UpdateSSBO(int bufferIndex, void* ssboData, size_t size) {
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

void Anubis::ComputeShader::Use(int workgroupCountX, int workgroupCountY, int workgroupCountZ) {
    glDispatchCompute(workgroupCountX, workgroupCountY, workgroupCountZ);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT);
}

void Anubis::ComputeShader::SetVector2(Math::Vector2 vec, const char* name) {
    GLint vec2Location = glGetUniformLocation(programID, name);
    glUniform2f(vec2Location, vec.x, vec.y);
}
void Anubis::ComputeShader::SetVector3(Math::Vector3 vec, const char* name) {
    GLint vec3Location = glGetUniformLocation(programID, name);
    glUniform3f(vec3Location, vec.x, vec.y, vec.z);
}
void Anubis::ComputeShader::SetVector4(Math::Vector4 vec, const char* name) {
    GLint vec4Location = glGetUniformLocation(programID, name);
    glUniform4f(vec4Location, vec.x, vec.y, vec.z, vec.w);
}
void Anubis::ComputeShader::SetInt(int integer, const char* name) {
    GLint intLocation = glGetUniformLocation(programID, name);

    glUniform1i(intLocation, integer);
}
void Anubis::ComputeShader::SetIntArray(const int* integers, int count, const char* name) {
    GLint intLocation = glGetUniformLocation(programID, name);
    glUniform1iv(intLocation, count, integers);
}
void Anubis::ComputeShader::SetUVec2Array(const GLuint64* handles, int count, const char* name) {
    GLint loc = glGetUniformLocation(programID, name);

    for (int i = 0; i < count; ++i) {
        GLuint low = static_cast<GLuint>(handles[i] & 0xFFFFFFFF);
        GLuint high = static_cast<GLuint>(handles[i] >> 32);

        glUniform2ui(loc + i, low, high);
    }
}
void Anubis::ComputeShader::SetIntAt(int value, const char* name, int index) {
    GLint loc = glGetUniformLocation(programID, name);
    if (loc != -1) {
        glUniform1i(loc + index, value);
    }
}
void Anubis::ComputeShader::SetUVec2Handle(GLuint64 handle, const char* name) {
    GLint loc = glGetUniformLocation(programID, name);
    if (loc != -1) {
        glUniform2ui(loc,
            static_cast<GLuint>(handle & 0xFFFFFFFF),
            static_cast<GLuint>(handle >> 32));
    }
}
void Anubis::ComputeShader::SetUVec2HandleAt(GLuint64 handle, const char* name, int index) {
    GLint loc = glGetUniformLocation(programID, name);
    if (loc != -1) {
        GLuint low = static_cast<GLuint>(handle & 0xFFFFFFFF);
        GLuint high = static_cast<GLuint>(handle >> 32);
        glUniform2ui(loc + index, low, high);
    }
}
void Anubis::ComputeShader::SetUVec2(GLuint64 handle, const char* name) {
    GLuint low = static_cast<GLuint>(handle & 0xFFFFFFFF);
    GLuint high = static_cast<GLuint>(handle >> 32);

    GLint loc = glGetUniformLocation(programID, name);
    glUniform2ui(loc, low, high);
}
void Anubis::ComputeShader::SetMatrix(Math::Matrix matrix, const char* name)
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
void Anubis::ComputeShader::SetFloatArray(const float* integers, int count, const char* name) {
    GLint intLocation = glGetUniformLocation(programID, name);
    glUniform1fv(intLocation, count, integers);
}
void Anubis::ComputeShader::SetFloat(float floatunit, const char* name) {
    GLint intLocation = glGetUniformLocation(programID, name);

    glUniform1f(intLocation, floatunit);
}
void Anubis::ComputeShader::SetVector2Array(Math::Vector2* array, size_t count, const char* name) {
    GLint location = glGetUniformLocation(programID, name);
    GLfloat* flatArray = new GLfloat[count * 2];
    for (size_t i = 0; i < count; ++i) {
        flatArray[i * 2] = array[i].x;
        flatArray[i * 2 + 1] = array[i].y;
    }

    glUniform2fv(location, count, flatArray);

    delete[] flatArray;

}
void Anubis::ComputeShader::SetIVector3Array(Math::IVector3* array, int count, const char* name) {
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
void Anubis::ComputeShader::SetVector3Array(Math::Vector3* array, int count, const char* name) {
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
void Anubis::ComputeShader::SetUIntArray(const unsigned int* uintegers, int count, const char* name) {
    GLint uintLocation = glGetUniformLocation(programID, name);
    glUniform1uiv(uintLocation, count, uintegers);
}
void Anubis::ComputeShader::SetVector4Array(Math::Vector4* array, int count, const char* name) {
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