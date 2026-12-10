

#include "Anubis/Anubis.hpp"
void Anubis::PersistentBuffer::Create(GLuint binding, size_t size) {
    this->size = size;
    glGenBuffers(1, &id);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, id);
    GLbitfield flags = GL_MAP_WRITE_BIT |
        GL_MAP_PERSISTENT_BIT |
        GL_MAP_COHERENT_BIT |
        GL_DYNAMIC_STORAGE_BIT;
    
    glBufferStorage(GL_SHADER_STORAGE_BUFFER, size, nullptr, flags);
    ptr = glMapBufferRange(GL_SHADER_STORAGE_BUFFER, 0, size, flags);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, binding, id);
}
void Anubis::Quad::Create(float off) {
    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glGenBuffers(1, &EBO);

    glBindVertexArray(VAO);

    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);
}
void Anubis::Quad::Draw() {
    glBindVertexArray(VAO);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
    glBindVertexArray(0);
}
Anubis::Quad::~Quad() {
    glDeleteVertexArrays(1, &VAO);
    glDeleteBuffers(1, &VBO);
    glDeleteBuffers(1, &EBO);
}
void Anubis::GLDebugCallback(GLenum source, GLenum type, GLuint id,
    GLenum severity, GLsizei length,
    const GLchar* message, const void* userParam) {
    std::cerr << "[GL DEBUG] " << message << "\n";
}
void Anubis::DebugMode() {
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(GLDebugCallback, nullptr);
}

void Anubis::Window::Init(int width, int height, int major, int minor, const char* caption) {
    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW\n";
        return;
    }
    size.x = (float)width;
    size.y = (float)height;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, major);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, minor);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_RESIZABLE, false);
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GL_TRUE);

    window = glfwCreateWindow(width, height, caption, nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create GLFW window\n";
        glfwTerminate();
        return;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(0);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "Failed to initialize GLAD\n";
        return;
    }

    lastTime = glfwGetTime();
}
float Anubis::Window::getFPS() {
    frameCount++;
    double now = glfwGetTime();
    double delta = now - lastTime;
    if (delta >= 1.0) {
        cachedFPS = (float)(frameCount / delta);
        frameCount = 0;
        lastTime = now;
    }
    return cachedFPS;
}
void Anubis::Window::DrawQuad(const Anubis::Quad& quad) {
    glBindVertexArray(quad.VAO);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
    glBindVertexArray(0);
}
void Anubis::Window::Clear() {
    glClear(GL_COLOR_BUFFER_BIT);
}
void Anubis::Window::Resize(int width, int height) {
    if (!window) return;
    size.x = static_cast<float>(width);
    size.y = static_cast<float>(height);
    glfwSetWindowSize(window, width, height);
    glViewport(0, 0, width, height);
}
void Anubis::Window::Close(){
    glfwDestroyWindow(window);
    glfwTerminate();
}