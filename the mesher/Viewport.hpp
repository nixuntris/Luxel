#pragma once
#include "Chunk.hpp"
#include "Misc.hpp"
#include "Anubis/AnubisMath.hpp"
#include "Anubis/Anubis.hpp"
#include "SoftwareRasterizer.h"
struct ViewPort {
	ShaderManager* shaders;
	GLuint emptyVAO, emptyFBO;
	//related to temporal upscaling
	bool showOffEdgeDetection = false;
	bool jitter = false;
	bool showMotionVector = false;
	const Math::Vector2 jitterOffset[16] = {
		{ 0.0000f, -0.1875f}, {-0.2500f,  0.1875f}, { 0.2500f, -0.3750f}, {-0.3750f, -0.0625f},
		{ 0.1250f,  0.2500f}, {-0.1250f, -0.2500f}, { 0.3750f,  0.0625f}, {-0.4375f,  0.3750f},
		{ 0.0625f, -0.4375f}, {-0.1875f, -0.1250f}, { 0.3125f,  0.1875f}, {-0.3125f, -0.3750f},
		{ 0.1875f,  0.0000f}, {-0.0625f,  0.3125f}, { 0.4375f, -0.2500f}, {-0.5000f,  0.0625f}
	};
	void DeleteHW() {
		glDeleteFramebuffers(1, &emptyFBO);
		glDeleteVertexArrays(1, &emptyVAO);
		emptyFBO = 0;
		emptyVAO = 0;
	}
	void InitHW(int renderWidth, int renderHeight) {
		glCreateVertexArrays(1, &emptyVAO);

		glCreateFramebuffers(1, &emptyFBO);
		glNamedFramebufferParameteri(emptyFBO, GL_FRAMEBUFFER_DEFAULT_WIDTH, renderWidth);
		glNamedFramebufferParameteri(emptyFBO, GL_FRAMEBUFFER_DEFAULT_HEIGHT, renderHeight);
	}
	void DrawVoxelsHW(GLuint program, int meshletCount, int renderWidth, int renderHeight, float renderPercentage) {
		if (meshletCount <= 0) return;

		glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

		GLint oldViewport[4];
		glGetIntegerv(GL_VIEWPORT, oldViewport);
		const GLboolean depthWas = glIsEnabled(GL_DEPTH_TEST);
		const GLboolean cullWas = glIsEnabled(GL_CULL_FACE);

		glBindFramebuffer(GL_FRAMEBUFFER, emptyFBO);
		glViewport(0, 0, renderWidth * renderPercentage, renderHeight*renderPercentage);
		glClipControl(GL_UPPER_LEFT, GL_NEGATIVE_ONE_TO_ONE);  

		glUseProgram(program);
		glBindVertexArray(emptyVAO);

		glDrawArraysInstanced(GL_TRIANGLES, 0, 64 * 36, meshletCount);

		glClipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);
		if (depthWas) glEnable(GL_DEPTH_TEST);
		if (cullWas)  glEnable(GL_CULL_FACE);

		glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
	}
	Plane planes[6];
	Math::Vector3 planeNormals[6];
	Anubis::Camera camera;
	float planeDs[6];
	bool raytracePrimaryRays = false;
	bool raytraceSecondaryRays = false; 
	float renderPercentage = 1;
	void Display(int frame, int wWidth,int wHeight) {
		if (showOffEdgeDetection) {
			shaders->edgeDetection.Use();
			shaders->edgeDetection.SetInt(frame, "frameIndex");
			shaders->edgeDetection.SetInt(wHeight, "resY");
			shaders->edgeDetection.SetInt(wWidth, "resX");
			shaders->edgeDetection.SetFloat(renderPercentage, "renderPercentage");
			shaders->edgeDetection.SetVector4({ 1.0f, 1.0f, 1.0f, 1.0f }, "color");
		}
		else if (showMotionVector) {

		}
		else {
			shaders->display.Use();
			shaders->display.SetInt(frame, "frameIndex");
			shaders->display.SetInt(wHeight, "resY");
			shaders->display.SetInt(wWidth, "resX");
			shaders->display.SetFloat(renderPercentage, "renderPercentage");
			shaders->display.SetVector4({ 1.0f, 1.0f, 1.0f, 1.0f }, "color");
		}
		

	}
	inline void FrustumCull(Matrix matView, Vector3 pos, Vector3 forward, int totalMeshletCount) {

		ExtractFrustumPlanes(matView, planes);

		for (int i = 0; i < 6; i++) {
			planeNormals[i].x = planes[i].normal.x;
			planeNormals[i].y = planes[i].normal.y;
			planeNormals[i].z = planes[i].normal.z;
			planeDs[i] = planes[i].d;
		}
		Anubis::SwitchShaderStage(shaders->frustumCull.programID);
		shaders->frustumCull.SetMatrix({ matView.m0,matView.m1,matView.m2,matView.m3,matView.m4,matView.m5,matView.m6,matView.m7,matView.m8,matView.m9,matView.m10,matView.m11,matView.m12,matView.m13,matView.m14,matView.m15 }, "matView");
		shaders->frustumCull.SetMatrix({ matProj.m0,matProj.m1,matProj.m2,matProj.m3,matProj.m4,matProj.m5,matProj.m6,matProj.m7,matProj.m8,matProj.m9,matProj.m10,matProj.m11,matProj.m12,matProj.m13,matProj.m14,matProj.m15 }, "matProj");
		shaders->frustumCull.SetVector3Array(planeNormals, 6, "planeNormals");
		shaders->frustumCull.SetFloatArray(planeDs, 6, "planeDs");
		shaders->frustumCull.SetVector3({ pos.x,pos.y,pos.z }, "camPos");
		shaders->frustumCull.SetFloat(renderPercentage, "renderPercentage");
		shaders->frustumCull.SetVector3({ forward.x,forward.y,forward.z }, "camForward");

		shaders->frustumCull.Use(totalMeshletCount / 32, 1, 1);
	}
	inline void RenderClouds(Matrix matView, int frame, Vector3 pos, Vector3 forward, Math::IVector2 resolution, float timeSpeed) {
		Anubis::SwitchShaderStage(shaders->clouds.programID);
		shaders->clouds.SetVector3({ pos.x,pos.y,pos.z }, "camPos");
		shaders->clouds.SetVector3({ forward.x,forward.y,forward.z }, "camForward");
		shaders->clouds.SetMatrix({ matView.m0,matView.m1,matView.m2,matView.m3,matView.m4,matView.m5,matView.m6,matView.m7,matView.m8,matView.m9,matView.m10,matView.m11,matView.m12,matView.m13,matView.m14,matView.m15 }, "matView");
		shaders->clouds.SetMatrix({ matProj.m0,matProj.m1,matProj.m2,matProj.m3,matProj.m4,matProj.m5,matProj.m6,matProj.m7,matProj.m8,matProj.m9,matProj.m10,matProj.m11,matProj.m12,matProj.m13,matProj.m14,matProj.m15 }, "matProj");
		shaders->clouds.SetInt(wx, "wx");
		shaders->clouds.SetInt(wy, "wy");
		shaders->clouds.SetInt(wz, "wz");
		shaders->clouds.SetVector2(jitterOffset[(jitter && frame % 16)], "jitter");
		shaders->clouds.SetFloat(timeSpeed, "timeSpeed");
		shaders->clouds.SetInt(resolution.width, "renderWidth");
		shaders->clouds.SetInt(resolution.height, "renderHeight");
		shaders->clouds.SetFloat(renderPercentage, "renderPercentage");
		shaders->clouds.SetInt(frame, "frameIndex");
		shaders->clouds.Use(resolution.width / 32, resolution.height / 32, 1);
	}
	inline void SecondaryRays(int sampleCount, Matrix matView, Vector3 pos, Vector3 forward, const std::vector<uint32_t> palette, int frame, float timeSpeed, Math::IVector2 resolution, World* world) {
		if (raytraceSecondaryRays) {
			Anubis::SwitchShaderStage(shaders->raytraceSecondaryRays.programID);
			shaders->raytraceSecondaryRays.SetVector3({ pos.x,pos.y,pos.z }, "camPos");
			shaders->raytraceSecondaryRays.SetVector3({ forward.x,forward.y,forward.z }, "camForward");
			shaders->raytraceSecondaryRays.SetMatrix({ matView.m0,matView.m1,matView.m2,matView.m3,matView.m4,matView.m5,matView.m6,matView.m7,matView.m8,matView.m9,matView.m10,matView.m11,matView.m12,matView.m13,matView.m14,matView.m15 }, "matView");
			shaders->raytraceSecondaryRays.SetMatrix({ matProj.m0,matProj.m1,matProj.m2,matProj.m3,matProj.m4,matProj.m5,matProj.m6,matProj.m7,matProj.m8,matProj.m9,matProj.m10,matProj.m11,matProj.m12,matProj.m13,matProj.m14,matProj.m15 }, "matProj");
			shaders->raytraceSecondaryRays.SetInt(wx, "wx");
			shaders->raytraceSecondaryRays.SetInt(wy, "wy");
			shaders->raytraceSecondaryRays.SetInt(wz, "wz");
			shaders->raytraceSecondaryRays.SetFloat(renderPercentage, "renderPercentage");
			shaders->raytraceSecondaryRays.SetFloat(timeSpeed, "timeSpeed");
			shaders->raytraceSecondaryRays.SetInt(resolution.width, "renderWidth");
			shaders->raytraceSecondaryRays.SetInt(resolution.height, "renderHeight");
			shaders->raytraceSecondaryRays.SetInt(sampleCount, "sampleCount");
			shaders->raytraceSecondaryRays.SetInt(frame, "frameIndex");
			shaders->raytraceSecondaryRays.Use(((resolution.width+32) / 32) * renderPercentage, ((resolution.height+32) / 32) * renderPercentage, 1);

			shaders->raytraceSecondaryRays.SetUIntArray(palette.data(), palette.size(), "packedColors");
		}
	}
	inline void RasterizeMeshes(Matrix matView, Vector3 pos, Vector3 forward, const std::vector<uint32_t> palette, int frame, int triangleCount, Math::IVector2 resolution, bool renderWater, int simulationResolution) {
		if (raytracePrimaryRays) {

			Anubis::SwitchShaderStage(shaders->primaryRays.programID);
			shaders->primaryRays.SetVector3({ pos.x,pos.y,pos.z }, "camPos");
			shaders->primaryRays.SetVector3({ forward.x,forward.y,forward.z }, "camForward");
			shaders->primaryRays.SetMatrix({ matView.m0,matView.m1,matView.m2,matView.m3,matView.m4,matView.m5,matView.m6,matView.m7,matView.m8,matView.m9,matView.m10,matView.m11,matView.m12,matView.m13,matView.m14,matView.m15 }, "matView");
			shaders->primaryRays.SetMatrix({ matProj.m0,matProj.m1,matProj.m2,matProj.m3,matProj.m4,matProj.m5,matProj.m6,matProj.m7,matProj.m8,matProj.m9,matProj.m10,matProj.m11,matProj.m12,matProj.m13,matProj.m14,matProj.m15 }, "matProj");
			shaders->primaryRays.SetInt(wx, "wx");
			shaders->primaryRays.SetInt(wy, "wy");
			shaders->primaryRays.SetInt(wz, "wz");
			shaders->primaryRays.SetUIntArray(palette.data(), palette.size(), "packedColors");
			shaders->primaryRays.SetInt(resolution.width, "renderWidth");
			shaders->primaryRays.SetInt(resolution.height, "renderHeight");
			shaders->primaryRays.SetInt(frame, "frameIndex");
			shaders->primaryRays.SetInt(0, "offset");
			shaders->primaryRays.SetFloat(renderPercentage, "renderPercentage");
			shaders->primaryRays.SetVector2(jitterOffset[(jitter && frame % 16)], "jitter");

			shaders->primaryRays.Use((resolution.width / 32) * renderPercentage, (resolution.height / 16) * renderPercentage, 1);

		}
		else {
			Anubis::SwitchShaderStage(shaders->rasterizer.programID);
			shaders->rasterizer.SetVector3({ pos.x,pos.y,pos.z }, "camPos");
			shaders->rasterizer.SetVector3({ forward.x,forward.y,forward.z }, "camForward");
			shaders->rasterizer.SetMatrix({ matView.m0,matView.m1,matView.m2,matView.m3,matView.m4,matView.m5,matView.m6,matView.m7,matView.m8,matView.m9,matView.m10,matView.m11,matView.m12,matView.m13,matView.m14,matView.m15 }, "matView");
			shaders->rasterizer.SetMatrix({ matProj.m0,matProj.m1,matProj.m2,matProj.m3,matProj.m4,matProj.m5,matProj.m6,matProj.m7,matProj.m8,matProj.m9,matProj.m10,matProj.m11,matProj.m12,matProj.m13,matProj.m14,matProj.m15 }, "matProj");
			shaders->rasterizer.SetInt(wx, "wx");
			shaders->rasterizer.SetInt(wy, "wy");
			shaders->rasterizer.SetInt(wz, "wz");
			shaders->rasterizer.SetUIntArray(palette.data(), palette.size(), "packedColors");
			shaders->rasterizer.SetInt(resolution.width, "renderWidth");
			shaders->rasterizer.SetInt(resolution.height , "renderHeight");
			shaders->rasterizer.SetInt(frame, "frameIndex");
			shaders->rasterizer.SetInt(0, "offset");
			shaders->rasterizer.SetFloat(renderPercentage, "renderPercentage");
			shaders->rasterizer.SetVector2(jitterOffset[(jitter && frame % 16)], "jitter");

			shaders->rasterizer.Use(floor(triangleCount), 1, 1);
		}
		if (renderWater) {
			Anubis::SwitchShaderStage(shaders->renderWater.programID);
			shaders->renderWater.SetVector3({ pos.x,pos.y,pos.z }, "camPos");
			shaders->renderWater.SetVector3({ forward.x,forward.y,forward.z }, "camForward");
			shaders->renderWater.SetMatrix({ matView.m0,matView.m1,matView.m2,matView.m3,matView.m4,matView.m5,matView.m6,matView.m7,matView.m8,matView.m9,matView.m10,matView.m11,matView.m12,matView.m13,matView.m14,matView.m15 }, "matView");
			shaders->renderWater.SetMatrix({ matProj.m0,matProj.m1,matProj.m2,matProj.m3,matProj.m4,matProj.m5,matProj.m6,matProj.m7,matProj.m8,matProj.m9,matProj.m10,matProj.m11,matProj.m12,matProj.m13,matProj.m14,matProj.m15 }, "matProj");
			shaders->renderWater.SetInt(wx, "wx");
			shaders->renderWater.SetInt(wy, "wy");
			shaders->renderWater.SetInt(wz, "wz");
			shaders->renderWater.SetUIntArray(palette.data(), palette.size(), "packedColors");
			shaders->renderWater.SetInt(resolution.width, "renderWidth");
			shaders->renderWater.SetInt(resolution.height, "renderHeight");
			shaders->rasterizer.SetFloat(renderPercentage, "renderPercentage");
			shaders->renderWater.SetInt(simulationResolution, "simulationResolution");
			shaders->renderWater.SetInt(frame, "frameIndex");
			shaders->renderWater.SetInt(0, "offset");
			shaders->renderWater.SetVector2(jitterOffset[(jitter && frame % 16)], "jitter");

			shaders->renderWater.Use((resolution.width / 32) * renderPercentage, (resolution.height / 16) * renderPercentage, 1);

		}
		

	}
	inline void RenderGrass(Matrix matView, Vector3 pos, Vector3 forward, int frame, Math::IVector2 resolution, int grass) {
		Anubis::SwitchShaderStage(shaders->grassRenderer.programID);
		shaders->grassRenderer.SetVector3({ pos.x,pos.y,pos.z }, "camPos");
		shaders->grassRenderer.SetVector3({ forward.x,forward.y,forward.z }, "camForward");
		shaders->grassRenderer.SetInt(resolution.width, "renderWidth");
		shaders->grassRenderer.SetInt(resolution.height, "renderHeight");
		shaders->grassRenderer.SetMatrix({ matView.m0,matView.m1,matView.m2,matView.m3,matView.m4,matView.m5,matView.m6,matView.m7,matView.m8,matView.m9,matView.m10,matView.m11,matView.m12,matView.m13,matView.m14,matView.m15 }, "matView");
		shaders->grassRenderer.SetMatrix({ matProj.m0,matProj.m1,matProj.m2,matProj.m3,matProj.m4,matProj.m5,matProj.m6,matProj.m7,matProj.m8,matProj.m9,matProj.m10,matProj.m11,matProj.m12,matProj.m13,matProj.m14,matProj.m15 }, "matProj");
		shaders->grassRenderer.SetInt(wx, "wx");
		shaders->grassRenderer.SetInt(wy, "wy");
		shaders->grassRenderer.SetInt(wz, "wz");
		shaders->grassRenderer.SetFloat(renderPercentage, "renderPercentage");
		shaders->grassRenderer.SetVector3Array(planeNormals, 6, "planeNormals");
		shaders->grassRenderer.SetFloatArray(planeDs, 6, "planeDs");
		shaders->grassRenderer.SetInt(frame, "frameIndex");
		shaders->grassRenderer.SetVector2(jitterOffset[(jitter && frame % 16)], "jitter");
		shaders->grassRenderer.Use(grass / 64, 1, 1);
		
	}
	const inline void RenderAnimatedObject(Matrix matView, AnimatedObject object[maxAnimationBatch],int objectCount, Vector3 pos, Vector3 forward, int frame, const std::vector<uint32_t> palette, Math::IVector2 resolution, StructureManager* structureManager) {
		Anubis::SwitchShaderStage(shaders->rasterizeAnimatedObjects.programID);
		shaders->rasterizeAnimatedObjects.SetVector3({ pos.x,pos.y,pos.z }, "camPos");
		shaders->rasterizeAnimatedObjects.SetVector3({ forward.x,forward.y,forward.z }, "camForward");
		shaders->rasterizeAnimatedObjects.SetMatrix({ matView.m0,matView.m1,matView.m2,matView.m3,matView.m4,matView.m5,matView.m6,matView.m7,matView.m8,matView.m9,matView.m10,matView.m11,matView.m12,matView.m13,matView.m14,matView.m15 }, "matView");
		shaders->rasterizeAnimatedObjects.SetMatrix({ matProj.m0,matProj.m1,matProj.m2,matProj.m3,matProj.m4,matProj.m5,matProj.m6,matProj.m7,matProj.m8,matProj.m9,matProj.m10,matProj.m11,matProj.m12,matProj.m13,matProj.m14,matProj.m15 }, "matProj");
		shaders->rasterizeAnimatedObjects.SetInt(wx, "wx");
		shaders->rasterizeAnimatedObjects.SetInt(wy, "wy");
		shaders->rasterizeAnimatedObjects.SetInt(wz, "wz");
		shaders->rasterizeAnimatedObjects.SetUIntArray(palette.data(), palette.size(), "packedColors");
		shaders->rasterizeAnimatedObjects.SetInt(resolution.width, "renderWidth");
		shaders->rasterizeAnimatedObjects.SetInt(resolution.height, "renderHeight");
		shaders->rasterizeAnimatedObjects.SetInt(frame, "frameIndex");
		shaders->rasterizeAnimatedObjects.SetFloat(renderPercentage, "renderPercentage");
		shaders->rasterizeAnimatedObjects.SetInt(0, "offset");
		StructureDataHolder* data = structureManager->structureList[object[0].objectType].GetSpecificVariant(object[0].currentAnimationTick);
		shaders->rasterizeAnimatedObjects.SetInt(data->map.size.x, "variantWorkSize");
		shaders->rasterizeAnimatedObjects.SetInt(data->map.size.x / 4, "batchChangeGetter");
		shaders->rasterizeAnimatedObjects.SetUVec2(data->map.handle, "handle");
		Math::Vector3 renderPosition[maxAnimationBatch];
		Math::Vector3 renderRotation[maxAnimationBatch];
		for (int i = 0; i < objectCount; i++) {
			renderPosition[i] = { object[i].position.x - data->map.size.x / 2,object[i].position.y - data->map.size.y / 2,object[i].position.z - data->map.size.z / 2};
			renderRotation[i] = { object[i].rotation.x * DEG2RAD,object[i].rotation.x * DEG2RAD,object[i].rotation.x * DEG2RAD};
		}
		shaders->rasterizeAnimatedObjects.SetVector2(jitterOffset[(jitter && frame % 16)], "jitter");
		shaders->rasterizeAnimatedObjects.SetVector3Array(renderPosition,objectCount, "renderPosition");
		shaders->rasterizeAnimatedObjects.SetVector3Array(renderRotation,objectCount, "renderRotation");
		shaders->rasterizeAnimatedObjects.Use((data->map.size.x / 4)* objectCount, data->map.size.y / 4, data->map.size.z / 4);
	}
	const inline void ClearAnimatedObjectData(AnimatedObject* object, StructureManager* structureManager) {
		Anubis::SwitchShaderStage(shaders->clearAnimatedObjects.programID);
		shaders->clearAnimatedObjects.SetInt(wx, "wx");
		shaders->clearAnimatedObjects.SetInt(wy, "wy");
		shaders->clearAnimatedObjects.SetInt(wz, "wz");
		StructureDataHolder* data = structureManager->structureList[object->objectType].GetSpecificVariant(object->oldAnimationTick);
		shaders->clearAnimatedObjects.SetUVec2(data->map.handle, "handle");
		shaders->clearAnimatedObjects.SetVector3({ object->position.x - data->map.size.x / 2,object->position.y - data->map.size.y / 2,object->position.z - data->map.size.z / 2 }, "renderPosition");
		shaders->clearAnimatedObjects.Use(data->map.size.x / 4, data->map.size.y / 4, data->map.size.z / 4);
	}
	const inline void SetAnimatedObjectData(AnimatedObject* object, StructureManager* structureManager) {
		Anubis::SwitchShaderStage(shaders->setAnimatedObjects.programID);
		shaders->setAnimatedObjects.SetInt(wx, "wx");
		shaders->setAnimatedObjects.SetInt(wy, "wy");
		shaders->setAnimatedObjects.SetInt(wz, "wz");
		StructureDataHolder* data = structureManager->structureList[object->objectType].GetSpecificVariant(object->currentAnimationTick);
		shaders->setAnimatedObjects.SetUVec2(data->map.handle, "handle");
		shaders->setAnimatedObjects.SetVector3({ object->position.x - data->map.size.x / 2,object->position.y - data->map.size.y / 2,object->position.z - data->map.size.z / 2 }, "renderPosition");
		shaders->setAnimatedObjects.Use(data->map.size.x / 4, data->map.size.y / 4, data->map.size.z / 4);
	}
	const inline void HizBuilder(Math::IVector2 resolution, int frame) {

		Anubis::SwitchShaderStage(shaders->hizBuilder.programID);
		shaders->hizBuilder.SetInt(frame - 1, "frameIndex");
		shaders->hizBuilder.SetInt(1, "buildLevel");
		shaders->hizBuilder.SetInt(resolution.width, "renderWidth");
		shaders->hizBuilder.SetInt(resolution.height, "renderHeight");
		shaders->hizBuilder.Use(resolution.width / 32, 1, resolution.height / 32);
	}
};