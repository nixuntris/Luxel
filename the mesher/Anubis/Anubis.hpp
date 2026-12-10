#pragma once
#include "glad/glad.h"
#include "GLFW/glfw3.h"
#include "iostream"
#include "AnubisMath.hpp"
#include <cinttypes>
#include <vector>
namespace KEY {
    typedef enum {
        KEY_NULL = 0,
        APOSTROPHE = 39,     // '
        COMMA = 44,          // ,
        MINUS = 45,          // -
        PERIOD = 46,         // .
        SLASH = 47,          // /
        ZERO = 48,
        ONE = 49,
        TWO = 50,
        THREE = 51,
        FOUR = 52,
        FIVE = 53,
        SIX = 54,
        SEVEN = 55,
        EIGHT = 56,
        NINE = 57,
        SEMICOLON = 59,      // ;
        EQUAL = 61,          // =
        A = 65,
        B = 66,
        C = 67,
        D = 68,
        E = 69,
        F = 70,
        G = 71,
        H = 72,
        I = 73,
        J = 74,
        K = 75,
        L = 76,
        M = 77,
        N = 78,
        O = 79,
        P = 80,
        Q = 81,
        R = 82,
        S = 83,
        T = 84,
        U = 85,
        V = 86,
        W = 87,
        X = 88,
        Y = 89,
        Z = 90,
        // Function keys
        SPACE = 32,
        ESCAPE = 256,
        ENTER = 257,
        TAB = 258,
        BACKSPACE = 259,
        INSERT = 260,
        DELETE = 261,
        RIGHT = 262,
        LEFT = 263,
        DOWN = 264,
        UP = 265,
        PAGE_UP = 266,
        PAGE_DOWN = 267,
        HOME = 268,
        END = 269,
        CAPS_LOCK = 280,
        SCROLL_LOCK = 281,
        NUM_LOCK = 282,
        PRINT_SCREEN = 283,
        PAUSE = 284,
        F1 = 290,
        F2 = 291,
        F3 = 292,
        F4 = 293,
        F5 = 294,
        F6 = 295,
        F7 = 296,
        F8 = 297,
        F9 = 298,
        F10 = 299,
        F11 = 300,
        F12 = 301,
        LEFT_SHIFT = 340,
        LEFT_CONTROL = 341,
        LEFT_ALT = 342,
        LEFT_SUPER = 343,    // Windows/Command key
        RIGHT_SHIFT = 344,
        RIGHT_CONTROL = 345,
        RIGHT_ALT = 346,
        RIGHT_SUPER = 347,   // Windows/Command key
        KB_MENU = 348,       // Menu key
    } KEYS;
    
}
namespace GL_EXT {
    typedef enum {
        GPU_IMAGE_COPY = GL_ARB_copy_image
    } EXTENSIONS;
}
namespace Anubis {

    struct PersistentBuffer {
        GLuint id;
        void* ptr;
        size_t size;

        void Create(GLuint binding, size_t size);
    };

    class Quad {
    private:
        float vertices[24] = {
            // positions       // colors
            -1.0f, -1.0f, 0.0f, 1,0,0,
             1.0f, -1.0f, 0.0f, 0,1,0,
             1.0f,  1.0f, 0.0f, 0,0,1,
            -1.0f,  1.0f, 0.0f, 1,1,1
        };
        unsigned int indices[6] = { 0,1,2, 2,3,0 };
    public:
        unsigned int VBO, VAO, EBO;

        void Create(float off = 0);
        //need vulkan alternative
        void Draw();
        //need vulkan alternative
        ~Quad();
        //need vulkan alternative
    };
    class Window {
    private:
        GLFWwindow* window = nullptr;
        double lastTime = 0.0;
        int frameCount = 0;
        float cachedFPS = 0.0f;

    public:
        Math::Vector2 size;

        void Init(int width, int height, int major, int minor, const char* caption);

        float getFPS();

        Math::Vector2 GetMousePos() {
            double mx = 0.0, my = 0.0;
            glfwGetCursorPos(window, &mx, &my);
            return Math::Vector2{ (float)mx, (float)(size.y - my) };
        }

        void DisableCursor() {
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        }
        void EnableCursor() {
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        }
        GLFWwindow* GetWindowHandle() {
            return window;
        }

        Math::Vector2 GetMousePosition() {
            double mx;
            double my;
            glfwGetCursorPos(window, &mx, &my);
            return Math::Vector2{ (float)mx,(float)my };
        }
        void SetMousePosition(Math::Vector2 pos) {
            glfwSetCursorPos(window, pos.x, pos.y);
        }
        void SetTitle(std::string txt) {
            glfwSetWindowTitle(window, txt.c_str());
        }
        void DrawQuad(const Quad& quad);
        //need vulkan alternative
        bool GetMouseButtonPressed(int button) {
            return glfwGetMouseButton(window, button) == GLFW_PRESS;
        }
        bool GetKeyPressed(int key) {
            return glfwGetKey(window, key) == GLFW_PRESS;
        }
        void Clear();
        void Resize(int width, int height);
        bool IsOpen() {
            return !glfwWindowShouldClose(window);
        }
        void UpdateBuffer() {
            glfwSwapBuffers(window);
            glfwPollEvents();
        }
        void Close();
    };
    class Camera {
    public:
        Math::Vector3 position;
        Math::Vector3 target;
        bool taggedIn = false;
        const inline Math::Vector3 GetTarget() {
            return Math::SubtractVector3(target, position);
        }
        const inline Math::Vector3 GetRight() {
            Math::Vector3 forward = GetForward();
            Math::Vector3 right = Math::NormalizeVector3(Math::CrossVector3(forward, { 0,1,0 })); // Reverse the order
            return right;
        }
        const inline Math::Vector3 GetForward() {
            return Math::NormalizeVector3(Math::SubtractVector3(target, position));
        }
        inline void Pitch(float angle) {
            Math::Vector3 targetd = Math::SubtractVector3(this->target, position);
            Math::Vector3 forward = Math::NormalizeVector3(Math::SubtractVector3(targetd, position));
            Math::Vector3 right = Math::NormalizeVector3(Math::CrossVector3({ 0,1,0 }, forward));
            this->target = Math::RotateVector3(targetd, right, angle);
        }
        inline void Yaw(float angle) {
            Math::Vector3 targeted = Math::SubtractVector3(target, position);
            targeted = Math::RotateVector3(targeted, { 0,1,0 }, angle);
            this->target = Math::AddVector3(position, targeted);

        }
        inline bool UpdateFREE(Math::Vector2 mousePos, Math::Vector2 oldMouse, Window window) {
            Math::Vector2 mouseDelta;
            mouseDelta.x = mousePos.x - oldMouse.x;
            mouseDelta.y = mousePos.y - oldMouse.y;
            double speed = (5+(window.GetKeyPressed(KEY::LEFT_SHIFT))*100) * 0.01;

            double sensitivity = 0.1;
            if (fabs(mouseDelta.x) < 0.01f) mouseDelta.x = 0.0f;
            if (fabs(mouseDelta.y) < 0.01f) mouseDelta.y = 0.0f;
            mouseDelta.x *= sensitivity;
            mouseDelta.y *= sensitivity;

            static double yaw = 0.0f;
            static double pitch = 0.0f;

            yaw += mouseDelta.x;
            pitch += mouseDelta.y;

            pitch = Math::Clamp(pitch, -89.0f, 89.0f);

            Math::Vector3 cameraFront;
            cameraFront.x = cos(Math::Radians(yaw)) * cos(Math::Radians(pitch));
            cameraFront.y = sin(Math::Radians(pitch));
            cameraFront.z = sin(Math::Radians(yaw)) * cos(Math::Radians(pitch));
            cameraFront = Math::NormalizeVector3(cameraFront);

            this->target = Math::AddVector3(position, cameraFront);
            if (window.GetKeyPressed(KEY::DOWN)) Pitch(speed);
            if (window.GetKeyPressed(KEY::UP)) Pitch(-speed);
            if (window.GetKeyPressed(KEY::RIGHT)) Yaw(speed);
            if (window.GetKeyPressed(KEY::LEFT)) Yaw(-speed);
            if (window.GetKeyPressed(KEY::W)) position = Math::AddVector3(position, Math::MultiplyVector3ByFloat(GetForward(), speed));
            if (window.GetKeyPressed(KEY::S)) position = Math::AddVector3(position, Math::MultiplyVector3ByFloat(GetForward(), -speed));
            if (window.GetKeyPressed(KEY::D)) position = Math::AddVector3(position, Math::MultiplyVector3ByFloat(GetRight(), -speed));
            if (window.GetKeyPressed(KEY::A)) position = Math::AddVector3(position, Math::MultiplyVector3ByFloat(GetRight(), speed));

            return false;
        }
    };

    inline void APIENTRY GLDebugCallback(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar* message, const void* userParam);
    //need vulkan alternative and renaming
    inline void DebugMode();
    //need vulkan alternative
}