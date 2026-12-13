#include "Anubis/AnubisShaders.hpp"


void Anubis::DisplayShader::SetIntArray(const int* integers, int count, const char* name) {
    GLint intLocation = glGetUniformLocation(shaderId, name);
    glUniform1iv(intLocation, count, integers);
}
void Anubis::DisplayShader::SetUIntArray(const unsigned int* integers, int count, const char* name) {
    GLint intLocation = glGetUniformLocation(shaderId, name);
    glUniform1uiv(intLocation, count, integers);
}
void Anubis::DisplayShader::SetFloatArray(const float* integers, int count, const char* name) {
    GLint intLocation = glGetUniformLocation(shaderId, name);
    glUniform1fv(intLocation, count, integers);
}
void Anubis::DisplayShader::Use() {
	glUseProgram(shaderId);
}
void Anubis::DisplayShader::LoadFromFile(const char* fragment, const char* vertex) {
    std::cout << fragment << " " << vertex << "\n";
    std::string fragmentShaderCode = LoadFile(fragment);
    std::string vertexShaderCode = LoadFile(vertex);
    const char* vertexShaderSource = vertexShaderCode.c_str();
    const char* fragmentShaderSource = fragmentShaderCode.c_str();
    Setup(vertexShaderSource, fragmentShaderSource);
}
void Anubis::DisplayShader::SetVector4Array(Math::Vector4* array, int count, const char* name) {
    const GLint location = glGetUniformLocation(programID, name);
    glUniform4fv(location, count, (GLfloat*)(array));
}
void Anubis::DisplayShader::SetVector3Array(Math::Vector3* array, int count, const char* name) {
    const GLint location = glGetUniformLocation(programID, name);
    glUniform3fv(location, count, (GLfloat*)(array));
}
void Anubis::DisplayShader::SetVector2Array(Math::Vector2* array, size_t count, const char* name) {
    const GLint location = glGetUniformLocation(programID, name);
    glUniform2fv(location, count, (GLfloat*)(array));
}
void Anubis::DisplayShader::CompileShaderFromSource(const char* fragment, const char* vertex) {
    Setup(vertex, fragment);
};

void Anubis::DisplayShader::CreateSSBO(int bufferIndex, size_t size)
{
    GLint maxBindings = 0;
    GLint maxBlockSize = 0;

    glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS, &maxBindings);
    glGetIntegerv(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &maxBlockSize);
    if (bufferIndex < 0 || bufferIndex >= maxBindings) {
        std::cerr << "SSBO ERROR: bufferIndex " << bufferIndex
            << " exceeds max bindings (" << maxBindings << ")\n";
        return;
    }
    if (size <= 0 || size > (size_t)maxBlockSize) {
        std::cerr << "SSBO ERROR: size " << size
            << " invalid or exceeds max block size (" << maxBlockSize << ")\n";
        return;
    }
    if (bufferIndex >= ssboIds.size() || bufferIndex >= inUsessbo.size()) {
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
        std::cerr << "SSBO ERROR: glBufferData failed (error " << err << ")" << " " << bufferIndex << "\n";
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
void Anubis::DisplayShader::ResizeSSBO(int bufferIndex, size_t newSize)
{
    GLint maxBindings = 0;
    GLint maxBlockSize = 0;

    glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS, &maxBindings);
    glGetIntegerv(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &maxBlockSize);

    if (bufferIndex < 0 || bufferIndex >= maxBindings) {
        std::cerr << "SSBO ERROR: bufferIndex " << bufferIndex
            << " exceeds max bindings (" << maxBindings << ")\n";
        return;
    }
    if (newSize == 0 || newSize > (size_t)maxBlockSize) {
        std::cerr << "SSBO ERROR: newSize " << newSize
            << " invalid or exceeds max block size (" << maxBlockSize << ")\n";
        return;
    }
    if (bufferIndex >= ssboIds.size() || bufferIndex >= inUsessbo.size()) {
        std::cerr << "SSBO ERROR: bufferIndex out of bounds for internal arrays\n";
        return;
    }
    if (!inUsessbo[bufferIndex] || ssboIds[bufferIndex] == 0) {
        CreateSSBO(bufferIndex, newSize);
        return;
    }

    GLuint oldId = ssboIds[bufferIndex];
    GLint oldSize = 0;
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, oldId);
    glGetBufferParameteriv(GL_SHADER_STORAGE_BUFFER, GL_BUFFER_SIZE, &oldSize);
    GLenum err = glGetError();
    if (err != GL_NO_ERROR || oldSize <= 0) {
        std::cerr << "SSBO ERROR: could not query old buffer size (" << err << ")\n";
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return;
    }

    if ((size_t)oldSize == newSize) {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return;
    }

    GLuint newId = 0;
    glGenBuffers(1, &newId);
    if (newId == 0) {
        std::cerr << "SSBO ERROR: glGenBuffers failed\n";
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return;
    }

    glBindBuffer(GL_COPY_READ_BUFFER, oldId);
    glBindBuffer(GL_COPY_WRITE_BUFFER, newId);

    glBufferData(GL_COPY_WRITE_BUFFER, newSize, nullptr, GL_DYNAMIC_DRAW);
    err = glGetError();
    if (err != GL_NO_ERROR) {
        std::cerr << "SSBO ERROR: resize glBufferData failed (error " << err << ")\n";
        glDeleteBuffers(1, &newId);
        glBindBuffer(GL_COPY_READ_BUFFER, 0);
        glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
        return;
    }

    glCopyBufferSubData(
        GL_COPY_READ_BUFFER,
        GL_COPY_WRITE_BUFFER,
        0, 0,
        (GLsizeiptr)std::min<GLint64>(oldSize, (GLint64)newSize)
    );
    err = glGetError();
    if (err != GL_NO_ERROR) {
        std::cerr << "SSBO ERROR: glCopyBufferSubData failed (error " << err << ")\n";
        glDeleteBuffers(1, &newId);
        glBindBuffer(GL_COPY_READ_BUFFER, 0);
        glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
        return;
    }

    glBindBuffer(GL_COPY_READ_BUFFER, 0);
    glBindBuffer(GL_COPY_WRITE_BUFFER, 0);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, bufferIndex, newId);
    err = glGetError();
    if (err != GL_NO_ERROR) {
        std::cerr << "SSBO ERROR: resize glBindBufferBase failed (error " << err << ")\n";
        glDeleteBuffers(1, &newId);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return;
    }

    ssboIds[bufferIndex] = newId;
    glDeleteBuffers(1, &oldId);

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}
void Anubis::DisplayShader::CreatePersistentSSBO(int bufferIndex, size_t size)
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
void Anubis::DisplayShader::ResizePersistentSSBO(int bufferIndex, size_t newSize)
{
    GLint maxBindings = 0;
    GLint maxBlockSize = 0;

    glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS, &maxBindings);
    glGetIntegerv(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &maxBlockSize);

    if (bufferIndex < 0 || bufferIndex >= maxBindings) {
        std::cerr << "SSBO ERROR: bufferIndex " << bufferIndex
            << " exceeds max bindings (" << maxBindings << ")\n";
        return;
    }
    if (newSize == 0 || newSize > (size_t)maxBlockSize) {
        std::cerr << "SSBO ERROR: newSize " << newSize
            << " invalid or exceeds max block size (" << maxBlockSize << ")\n";
        return;
    }
    if (bufferIndex >= ssboIds.size() || bufferIndex >= inUsessbo.size()
        || bufferIndex >= ssboPointers.size()) {
        std::cerr << "SSBO ERROR: bufferIndex out of bounds for internal arrays\n";
        return;
    }
    if (!inUsessbo[bufferIndex] || ssboIds[bufferIndex] == 0) {
        CreatePersistentSSBO(bufferIndex, newSize);
        return;
    }

    GLuint oldId = ssboIds[bufferIndex];

    GLint oldSize = 0;
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, oldId);
    glGetBufferParameteriv(GL_SHADER_STORAGE_BUFFER, GL_BUFFER_SIZE, &oldSize);
    GLenum err = glGetError();
    if (err != GL_NO_ERROR || oldSize <= 0) {
        std::cerr << "SSBO ERROR: could not query old buffer size (error " << err << ")\n";
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return;
    }

    if ((size_t)oldSize == newSize) {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return; // no-op
    }

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, oldId);
    if (!glUnmapBuffer(GL_SHADER_STORAGE_BUFFER)) {
        std::cerr << "SSBO ERROR: glUnmapBuffer failed on old buffer\n";
    }
    ssboPointers[bufferIndex] = nullptr;

    GLuint newId = 0;
    glGenBuffers(1, &newId);
    if (newId == 0) {
        std::cerr << "SSBO ERROR: glGenBuffers failed\n";
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return;
    }

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, newId);
    glBufferStorage(
        GL_SHADER_STORAGE_BUFFER,
        newSize,
        nullptr,
        GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT
    );
    err = glGetError();
    if (err != GL_NO_ERROR) {
        std::cerr << "SSBO ERROR: resize glBufferStorage failed (error " << err << ")\n";
        glDeleteBuffers(1, &newId);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return;
    }

    glBindBuffer(GL_COPY_READ_BUFFER, oldId);
    glBindBuffer(GL_COPY_WRITE_BUFFER, newId);
    glCopyBufferSubData(
        GL_COPY_READ_BUFFER,
        GL_COPY_WRITE_BUFFER,
        0, 0,
        (GLsizeiptr)std::min<GLint64>((GLint64)oldSize, (GLint64)newSize)
    );
    err = glGetError();
    if (err != GL_NO_ERROR) {
        std::cerr << "SSBO ERROR: glCopyBufferSubData failed (error " << err << ")\n";
        glDeleteBuffers(1, &newId);
        glBindBuffer(GL_COPY_READ_BUFFER, 0);
        glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return;
    }
    glBindBuffer(GL_COPY_READ_BUFFER, 0);
    glBindBuffer(GL_COPY_WRITE_BUFFER, 0);

    void* ptr = glMapBufferRange(
        GL_SHADER_STORAGE_BUFFER,
        0, newSize,
        GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT
    );
    err = glGetError();
    if (ptr == nullptr || err != GL_NO_ERROR) {
        std::cerr << "SSBO ERROR: resize glMapBufferRange failed (error " << err << ")\n";
        glDeleteBuffers(1, &newId);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return;
    }
    ssboPointers[bufferIndex] = ptr;

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, bufferIndex, newId);
    err = glGetError();
    if (err != GL_NO_ERROR) {
        std::cerr << "SSBO ERROR: resize glBindBufferBase failed (error " << err << ")\n";
        glDeleteBuffers(1, &newId);
        ssboPointers[bufferIndex] = nullptr;
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return;
    }

    ssboIds[bufferIndex] = newId;
    glDeleteBuffers(1, &oldId);  

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}
void Anubis::DisplayShader::DeleteSSBO(int bufferIndex)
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
void Anubis::DisplayShader::UpdateSSBO(int bufferIndex, const void* data, size_t size, size_t startPoint)
{
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssboIds[bufferIndex]);
    glBufferSubData(GL_SHADER_STORAGE_BUFFER,startPoint,size,data);
}
void Anubis::DisplayShader::SetVector2(Math::Vector2 vec, const char* name) {
    GLint vec2Location = glGetUniformLocation(shaderId, name);
    glUniform2f(vec2Location, vec.x, vec.y);
}
void Anubis::DisplayShader::SetVector3(Math::Vector3 vec, const char* name) {
    GLint vec3Location = glGetUniformLocation(shaderId, name);
    glUniform3f(vec3Location, vec.x, vec.y, vec.z);
}
void Anubis::DisplayShader::SetMatrix(Math::Matrix matrix, const char* name, bool mat)
{
    GLint matrixLocation = glGetUniformLocation(shaderId, name);
    if (matrixLocation != -1)
    {
        glUniformMatrix4fv(matrixLocation,1,mat,&matrix.m0);
    }
}

void Anubis::DisplayShader::SetVector4(Math::Vector4 vec, const char* name) {
    GLint vec4Location = glGetUniformLocation(shaderId, name);
    glUniform4f(vec4Location, vec.x, vec.y, vec.z, vec.w);
}

void Anubis::DisplayShader::SetUVec2(GLuint64 handle, const char* name) {
    GLuint low = static_cast<GLuint>(handle & 0xFFFFFFFF);
    GLuint high = static_cast<GLuint>(handle >> 32);

    GLint loc = glGetUniformLocation(shaderId, name);
    glUniform2ui(loc, low, high);
}
void Anubis::DisplayShader::SetInt(int integer, const char* name) {
    GLint intLocation = glGetUniformLocation(shaderId, name);
    glUniform1i(intLocation, integer);
}
void Anubis::DisplayShader::SetUInt(unsigned int uinteger, const char* name) {
    GLint uintLocation = glGetUniformLocation(shaderId, name);
    glUniform1ui(uintLocation, uinteger);
}
void Anubis::DisplayShader::SetFloat(float floatunit, const char* name) {
    GLint intLocation = glGetUniformLocation(shaderId, name);
    glUniform1f(intLocation, floatunit);
}
void Anubis::SwitchShaderStage(GLint programID)
{
    glUseProgram(programID);
}
void Anubis::DisplayShader::Setup(const char* vertex, const char* fragment) {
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