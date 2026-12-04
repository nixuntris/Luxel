#include "raylib.h"
#include "imgui_impl_glfw.h"
#include "raymath.h"
#include <float.h>
#include <map>
#include "SoftwareRasterizer.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "NoiseGen.hpp"
#include "Chunk.hpp"
#include "Misc.hpp"
#include <thread>
#include <chrono>
#include "Structure.hpp"
#include "ParticleManager.hpp"
#include "Viewport.hpp"
#include "MagicaVoxelFileParser.hpp"

#include <immintrin.h>
inline void UpdateGI(World* world, int chunkX, int chunkY, int chunkZ, float diffusion, float decay) {
	int id = chunkY * (wx * wz) + chunkZ * wx + chunkX;
	auto& cd = world->chunkData[id];

	cd.stable = true;

	const __m256 factor = _mm256_set1_ps(diffusion * decay);
	const __m256 half = _mm256_set1_ps(0.5f);
	const __m256 zero = _mm256_setzero_ps();
	const __m256 maxVal = _mm256_set1_ps(255.0f);

	for (int lz = 0; lz < 32; lz++) {
		for (int ly = 0; ly < 32; ly++) {
			int lx = 0;

			for (; lx < 32; lx += 8) {
				uint32_t sums[8] = {};
				bool active[8];

				for (int i = 0; i < 8; i++) {
					int x = lx + i;
					int bit = (lz * 32 + ly) * 32 + x;
					active[i] = !(cd.lod == 1 && !cd.skipped && ((cd.bitmap[bit >> 5] >> (bit & 31)) & 1u));
				}

				for (int dx = -1; dx <= 1; dx++) {
					for (int dy = -1; dy <= 1; dy++) {
						for (int dz = -1; dz <= 1; dz++) {
							if (dx == 0 && dy == 0 && dz == 0) continue;

							for (int i = 0; i < 8; i++) {
								if (!active[i]) continue;

								int nx = lx + i + dx;
								int ny = ly + dy;
								int nz = lz + dz;

								int ncx = chunkX + (nx >> 5);
								nx &= 31;

								int ncy = chunkY + (ny >> 5);
								ny &= 31;

								int ncz = chunkZ + (nz >> 5);
								nz &= 31;

								if (ncx < 0 || ncx >= wx ||
									ncy < 0 || ncy >= wy ||
									ncz < 0 || ncz >= wz) continue;

								int nid = ncy * (wx * wz) + ncz * wx + ncx;
								auto& ncd = world->chunkData[nid];

								if (ncd.lod == 1 && !ncd.skipped) {
									int bit = (nz * 32 + ny) * 32 + nx;
									if ((ncd.bitmap[bit >> 5] >> (bit & 31)) & 1u) continue;
								}

								sums[i] += ncd.gridA[(nz * 32 + ny) * 32 + nx];
							}
						}
					}
				}

				__m256i sum = _mm256_load_si256((__m256i*)sums);
				__m128i emissive8 = _mm_loadl_epi64((__m128i*)(cd.emissive + IDX(lx, ly, lz, 32)));
				__m256 emissive = _mm256_cvtepi32_ps(_mm256_cvtepu8_epi32(emissive8));

				__m256 value = _mm256_add_ps(_mm256_mul_ps(_mm256_cvtepi32_ps(sum), factor),emissive);

				value = _mm256_min_ps(maxVal,_mm256_max_ps(zero, _mm256_add_ps(value, half)));

				__m256i result = _mm256_cvttps_epi32(value);

				int32_t output[8];
				_mm256_store_si256((__m256i*)output, result);

				for (int i = 0; i < 8; i++) {
					if (!active[i]) continue;

					int idx = IDX(lx + i, ly, lz, 32);
					cd.gridB[idx] = output[i];

					if (output[i] != cd.gridA[idx])
						cd.stable = false;
				}
			}
		}
	}
}

inline void UpdateGIEmpty(World* world, int chunkX, int chunkY, int chunkZ, float diffusion, float decay) {
	int id = chunkY * (wx * wz) + chunkZ * wx + chunkX;
	auto& cd = world->chunkData[id];
	cd.stable = true;

	const __m256 factor = _mm256_set1_ps(diffusion * decay * (26.0f / 6.0f));
	const __m256 emissiveScale = _mm256_set1_ps(1.0f);
	const __m256 half = _mm256_set1_ps(0.5f);
	const __m256 zero = _mm256_setzero_ps();
	const __m256 maxVal = _mm256_set1_ps(255.0f);

	for (int lx = 0; lx < chunkSize; lx++) {
		for (int ly = 0; ly < chunkSize; ly++) {
			int z = 1;

			for (; z <= chunkSize - 9; z += 8) {
				int idx = IDX(lx, ly, z, chunkSize);

				if (lx == 0 || ly == 0 || lx == chunkSize - 1 || ly == chunkSize - 1) {
					break;
				}

				__m256 sum = _mm256_cvtepi32_ps(_mm256_setzero_si256());

				__m128i a = _mm_loadl_epi64((__m128i*)(cd.gridA + idx - chunkSize * chunkSize));
				__m128i b = _mm_loadl_epi64((__m128i*)(cd.gridA + idx + chunkSize * chunkSize));
				__m128i c = _mm_loadl_epi64((__m128i*)(cd.gridA + idx - chunkSize));
				__m128i d = _mm_loadl_epi64((__m128i*)(cd.gridA + idx + chunkSize));
				__m128i e = _mm_loadl_epi64((__m128i*)(cd.gridA + idx - 1));
				__m128i f = _mm_loadl_epi64((__m128i*)(cd.gridA + idx + 1));

				__m256i ai = _mm256_cvtepu8_epi32(a);
				__m256i bi = _mm256_cvtepu8_epi32(b);
				__m256i ci = _mm256_cvtepu8_epi32(c);
				__m256i di = _mm256_cvtepu8_epi32(d);
				__m256i ei = _mm256_cvtepu8_epi32(e);
				__m256i fi = _mm256_cvtepu8_epi32(f);

				__m256i si = _mm256_add_epi32(_mm256_add_epi32(ai, bi),_mm256_add_epi32(_mm256_add_epi32(ci, di),_mm256_add_epi32(ei, fi)));

				__m256 values = _mm256_add_ps(_mm256_mul_ps(_mm256_cvtepi32_ps(si), factor),_mm256_loadu_ps((float*)(cd.emissive + idx)));

				values = _mm256_min_ps(maxVal, _mm256_max_ps(zero, _mm256_add_ps(values, half)));

				__m256i result = _mm256_cvttps_epi32(values);

				alignas(32) int output[8];
				_mm256_store_si256((__m256i*)output, result);

				for (int i = 0; i < 8; i++) {
					cd.gridB[idx + i] = (uint8_t)output[i];
					if (output[i] != cd.gridA[idx + i])
						cd.stable = false;
				}
			}

			for (; z < chunkSize - 1; z++) {
				int idx = IDX(lx, ly, z, chunkSize);

				uint32_t sum = cd.gridA[idx - chunkSize * chunkSize] + cd.gridA[idx + chunkSize * chunkSize] + cd.gridA[idx - chunkSize] + cd.gridA[idx + chunkSize] + cd.gridA[idx - 1] + cd.gridA[idx + 1];

				float value = sum * (diffusion * decay * (26.0f / 6.0f)) + cd.emissive[idx];
				uint8_t result = (uint8_t)std::min(255.0f, std::max(0.0f, value + 0.5f));

				cd.gridB[idx] = result;
				if (result != cd.gridA[idx])
					cd.stable = false;
			}
		}
	}

	for (int lx = 0; lx < chunkSize; lx++) {
		for (int ly = 0; ly < chunkSize; ly++) {
			for (int lz = 0; lz < chunkSize; lz++) {
				if (lx != 0 && ly != 0 && lz != 0 &&
					lx != chunkSize - 1 && ly != chunkSize - 1 && lz != chunkSize - 1)
					continue;

				int idx = IDX(lx, ly, lz, chunkSize);
				uint32_t sum = 0;

				for (int dx = -1; dx <= 1; dx++) {
					for (int dy = -1; dy <= 1; dy++) {
						for (int dz = -1; dz <= 1; dz++) {
							if (dx == 0 && dy == 0 && dz == 0) continue;

							int nx = lx + dx;
							int ny = ly + dy;
							int nz = lz + dz;

							int ncx = chunkX + (nx >> 5);
							nx &= 31;
							int ncy = chunkY + (ny >> 5);
							ny &= 31;
							int ncz = chunkZ + (nz >> 5);
							nz &= 31;

							if (ncx < 0 || ncx >= wx || ncy < 0 || ncy >= wy || ncz < 0 || ncz >= wz) continue;

							int nid = ncy * (wx * wz) + ncz * wx + ncx;
							sum += world->chunkData[nid].gridA[IDX(nx, ny, nz, chunkSize)];
						}
					}
				}

				float value = sum * diffusion * decay + cd.emissive[idx];
				uint8_t result = (uint8_t)std::min(255.0f, std::max(0.0f, value + 0.5f));

				cd.gridB[idx] = result;
				if (result != cd.gridA[idx]) cd.stable = false;
			}
		}
	}
}
void AllocateData(int x0, int y0, int z0, int x1, int y1, int z1, World* world) {
	for (int x = std::max(x0 - 1, 0); x <= std::min(x1 + 1, wx - 1); x++)
		for (int y = std::max(y0 - 1, 0); y <= std::min(y1 + 1, wy - 1); y++)
			for (int z = std::max(z0 - 1, 0); z <= std::min(z1 + 1, wz - 1); z++) {
				if (world->chunkData[y * (wx * wz) + z * wx + x].gridA != nullptr) continue;
				world->chunkData[y * (wx * wz) + z * wx + x].stable = false;
				world->chunkData[y * (wx * wz) + z * wx + x].gridA = (uint8_t*)MemAlloc(chunkSize * chunkSize * chunkSize * sizeof(float));
				world->chunkData[y * (wx * wz) + z * wx + x].gridB = (uint8_t*)MemAlloc(chunkSize * chunkSize * chunkSize * sizeof(float));
				world->chunkData[y * (wx * wz) + z * wx + x].emissive = (uint8_t*)MemAlloc(chunkSize * chunkSize * chunkSize * sizeof(float));
				for (int i = 0; i < chunkSize * chunkSize * chunkSize; i++) {
					world->chunkData[y * (wx * wz) + z * wx + x].gridA[i] = 0.0f;
					world->chunkData[y * (wx * wz) + z * wx + x].gridB[i] = 0.0f;
					world->chunkData[y * (wx * wz) + z * wx + x].emissive[i] = 0.0f;
				}
				world->chunkData[y * (wx * wz) + z * wx + x].probeData = true;
			}
}
void InitializeBitmap(int x0, int y0, int z0, int x1, int y1, int z1, World* world) {
	for (int x = std::max(x0 - 1, 0); x <= std::min(x1 + 1, wx - 1); x++)
		for (int y = std::max(y0 - 1, 0); y <= std::min(y1 + 1, wy - 1); y++)
			for (int z = std::max(z0 - 1, 0); z <= std::min(z1 + 1, wz - 1); z++) {
				if (world->handle.handle[y * (wx * wz) + z * wx + x].filled == 0) {
					if (world->chunkData[y * (wx * wz) + z * wx + x].bitmap != nullptr) continue;
					world->chunkData[y * (wx * wz) + z * wx + x].bitmap = (uint32_t*)MemAlloc(chunkSize * chunkSize * chunkSize / 32 * sizeof(uint32_t));
					for (int i = 0; i < chunkSize * chunkSize * chunkSize / 32; i++) world->chunkData[y * (wx * wz) + z * wx + x].bitmap[i] = 0;
					for (int lx = 0; lx < chunkSize; lx++)
						for (int ly = 0; ly < chunkSize; ly++)
							for (int lz = 0; lz < chunkSize; lz++) {
								if (world->ReadVoxel(x * chunkSize + lx, y * chunkSize + ly, z * chunkSize + lz) != 0) {
									int bit = (lz * chunkSize + ly) * chunkSize + lx;
									world->chunkData[y * (wx * wz) + z * wx + x].bitmap[bit >> 5] |= (1u << (bit & 31));
								}
							}
				}
			}
}
void DeleteData(int x0, int y0, int z0, int x1, int y1, int z1, World* world) {

	for (int x = std::max(x0 - 1, 0); x <= std::min(x1 + 1, wx - 1); x++)
		for (int y = std::max(y0 - 1, 0); y <= std::min(y1 + 1, wy - 1); y++)
			for (int z = std::max(z0 - 1, 0); z <= std::min(z1 + 1, wz - 1); z++) {
				if (world->handle.handle[y * (wx * wz) + z * wx + x].filled == 0) delete world->chunkData[y * (wx * wz) + z * wx + x].bitmap;
			}
}
void UpdateGIAll(World* world, float diffusion, float decay, int it, const int ecx, const int ecy, const int ecz) {
	const int h = chunkSize / 2;
	const int sleepTime = 5;
	double giTime = 0.0;
	double giEmptyTime = 0.0;
	uint64_t giCount = 0;
	uint64_t giEmptyCount = 0;

	const int R = (it + chunkSize - 1) / chunkSize + 1;

	const int dx0 = std::max(0, ecx - R), dx1 = std::min(wx - 1, ecx + R);
	const int dy0 = std::max(0, ecy - R), dy1 = std::min(wy - 1, ecy + R);
	const int dz0 = std::max(0, ecz - R), dz1 = std::min(wz - 1, ecz + R);
	auto t0 = std::chrono::high_resolution_clock::now();
#pragma omp parallel for collapse(3) reduction(+:giTime, giEmptyTime, giCount, giEmptyCount)
	for (int x = dx0; x <= dx1; x++)
		for (int y = dy0; y <= dy1; y++)
			for (int z = dz0; z <= dz1; z++) {
				if (world->handle.handle[y * (wx * wz) + z * wx + x].filled == 0 && !world->chunkData[y * (wx * wz) + z * wx + x].skipped) {
					if (world->chunkData[y * (wx * wz) + z * wx + x].activity > sleepTime) {
						continue;
					}
					
					if (world->handle.handle[y * (wx * wz) + z * wx + x].lod != 0) {
						auto start = std::chrono::high_resolution_clock::now();

						UpdateGI(world, x, y, z, diffusion, decay);

						auto end = std::chrono::high_resolution_clock::now();

						giTime += std::chrono::duration<double, std::micro>(end - start).count();
						giCount++;
					}
					else {
						auto start = std::chrono::high_resolution_clock::now();

						UpdateGIEmpty(world, x, y, z, diffusion, decay);

						auto end = std::chrono::high_resolution_clock::now();

						giEmptyTime += std::chrono::duration<double, std::micro>(end - start).count();
						giEmptyCount++;
					}

				}
			}
	auto t1 = std::chrono::high_resolution_clock::now();
	std::cout << "UpdateGI: " << std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count() << " ms\n";
	int activeRegions = 0;
	auto t2 = std::chrono::high_resolution_clock::now();



	#pragma omp parallel for collapse(3) reduction(+:activeRegions)
	for (int x = dx0; x <= dx1; x++)
		for (int y = dy0; y <= dy1; y++)
			for (int z = dz0; z <= dz1; z++) {
				int id = y * (wx * wz) + z * wx + x;
				auto& cd = world->chunkData[id];

				if (cd.activity > sleepTime)
					activeRegions++;

				if (cd.stable) {
					cd.activity++;
					continue;
				}

				cd.activity = 0;

				if (world->handle.handle[id].filled == 0 && !cd.skipped) {
					std::swap(cd.gridA, cd.gridB);
				}
			}

	for (int x = dx0; x <= dx1; x++)
		for (int y = dy0; y <= dy1; y++)
			for (int z = dz0; z <= dz1; z++) {
				int id = y * (wx * wz) + z * wx + x;
				auto& cd = world->chunkData[id];

				if (cd.stable || cd.skipped ||
					world->handle.handle[id].filled != 0)
					continue;

				for (int dx = -1; dx <= 1; dx++)
					for (int dy = -1; dy <= 1; dy++)
						for (int dz = -1; dz <= 1; dz++) {
							int nx = x + dx;
							int ny = y + dy;
							int nz = z + dz;

							if (nx < 0 || nx >= wx ||
								ny < 0 || ny >= wy ||
								nz < 0 || nz >= wz)
								continue;

							int nid = ny * (wx * wz) + nz * wx + nx;

							world->chunkData[nid].activity = 0;
						}
			}


	auto t3 = std::chrono::high_resolution_clock::now();
	std::cout << "Swap: " << std::chrono::duration_cast<std::chrono::milliseconds>(t3 - t2).count() << " ms\n";
	std::cout << "\n--- GI Performance ---\n";
	std::cout << "Inactive regions: " << activeRegions << "\n";
	std::cout << "UpdateGI:\n";
	std::cout << "  Calls: " << giCount << "\n";
	std::cout << "  Total: " << giTime / 1000.0 << " ms\n";
	std::cout << "  Average: " << (giCount ? giTime / giCount : 0.0) << " us\n";

	std::cout << "UpdateGIEmpty:\n";
	std::cout << "  Calls: " << giEmptyCount << "\n";
	std::cout << "  Total: " << giEmptyTime / 1000.0 << " ms\n";
	std::cout << "  Average: " << (giEmptyCount ? giEmptyTime / giEmptyCount : 0.0) << " us\n";

}
class App {
	Anubis::Window window;
	ShaderManager shaders;
	World world;
	Settings graphicsSettings;
	ViewPort viewPort;
	ParticleRender particleRenderer;
	StructureManager structureManager;
	Math::IVector2 resolution = { 3840,2160 };
	int currentResolutionWindow = 3;
	float timeSpeed = 0.0004;
	int sampleCount = 1;
	int maxMeshUpdate = 2;
	int editSize = 5;
	int renderDistance = 500;
	int selectedColorIndex = 0; // Keep track of selection
	bool spawnAnimatedObjects = false;
	bool menuOpen = false;
	bool mainMenu = false;
	bool releasedMenu = false;
	int frame = 0;
	VoxFileManager manager;
public:
	App() {
		//Implement HiZ for meshlets (Not as necessary right now, but don't know how it will perform on weaker hardware and might need it, IDK)
		//Optimize ray traversal
		//Now only make far away chunks not actually get generated, since you can approximate the blocks (especially easy with the desert or mountains)
		//Fix the editing for chunks that were skipped, as they have a problem of not properly being regenerated 
		//Implement different water simulation resolutions for lodded chunks in cellular automata
		resolution.width = graphicsSettings.resolutions[currentResolutionWindow].width;
		resolution.height = graphicsSettings.resolutions[currentResolutionWindow].height;

		matProj = MatrixPerspective(90 * DEG2RAD, ((double)resolution.width / (double)resolution.height), 0.1, 100000.0);

		window.Init(resolution.width, resolution.height, 4, 6, "Luxel - CAGI CPU test");
		window.DisableCursor();
		window.Resize(800, 1000);

		omp_set_num_threads(32);
		viewPort.camera.target = { 0,1,0 };
		SetRandomSeed(100);
		shaders.Load();
		int maxSSBOCount = 0;
		glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS, &maxSSBOCount);
		shaders.display.CreatePersistentSSBO(9, sizeof(int) * 2 + 1024 * 1024 * 2 * sizeof(int));
		shaders.display.CreateSSBO(10, maxGPUBatch * sizeof(Math::IVector3));
		IMGUI_CHECKVERSION();
		ImGui::CreateContext();
		ImGuiIO& io = ImGui::GetIO();
		io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
		ImGui::StyleColorsDark();

		world.totalTriangleCount = 59259259 / 2;
		world.totalMeshletCount = world.totalTriangleCount / 64;
		shaders.display.CreateSSBO(3, sizeof(world.handle));
		const int overHead = 4;
		shaders.display.CreatePersistentSSBO(5, (world.totalMeshletCount + 1) * sizeof(int) * overHead);
		shaders.display.CreatePersistentSSBO(2, world.totalTriangleCount * sizeof(uint32_t) * overHead);
		shaders.display.CreatePersistentSSBO(6, world.totalTriangleCount * sizeof(uint32_t) * overHead);
		shaders.display.CreatePersistentSSBO(7, world.totalMeshletCount * 6 * sizeof(float) * overHead);
		shaders.display.CreateSSBO(20, maxGrassCount * 3 * sizeof(float));
		ImGui_ImplGlfw_InitForOpenGL(window.GetWindowHandle(), true);
		ImGui_ImplOpenGL3_Init("#version 460");
		viewPort.shaders = &shaders;
		structureManager.Init();
		
	}
	inline void DebugMenu(double grassTimeMs, double frustumTimeMs, double rasterTimeMs, double secondaryRaysMs, double waterMs, int trianglesRendered) {
		if (window.GetKeyPressed(KEY_K) && releasedMenu) {
			menuOpen = !menuOpen;
			releasedMenu = false;
		}
		if (!window.GetKeyPressed(KEY_K)) {
			releasedMenu = true;
		}
		if (menuOpen) {
			window.EnableCursor();
			structureManager.EditorView();

			float padding = 10.0f;

			float resWidth = 250.0f;
			ImGui::SetNextWindowPos(ImVec2(resolution.width - resWidth - padding, padding), ImGuiCond_Always);
			ImGui::SetNextWindowSize(ImVec2(resWidth, 0), ImGuiCond_Always);

			ImGui::Begin("Resolution Settings");
			ImGui::Text("Select Screen Resolution:");
			ImGui::Separator();

			for (int i = 0; i < 5; ++i) {
				std::string resLabel = std::string(graphicsSettings.resolutions[i].name) +
					" (" + std::to_string(graphicsSettings.resolutions[i].width) +
					"x" + std::to_string(graphicsSettings.resolutions[i].height) + ")";
				if (currentResolutionWindow == i) {
					ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.7f, 0.2f, 1.0f));
				}

				if (ImGui::Button(resLabel.c_str(), ImVec2(-1, 0))) {
					currentResolutionWindow = i;
					window.Resize(graphicsSettings.resolutions[currentResolutionWindow].width, graphicsSettings.resolutions[currentResolutionWindow].height);

					resolution.width = graphicsSettings.resolutions[currentResolutionWindow].width;
					resolution.height = graphicsSettings.resolutions[currentResolutionWindow].height;
					shaders.display.DeleteSSBO(0);
					shaders.display.DeleteSSBO(1);
					shaders.display.DeleteSSBO(4);
					shaders.display.CreateSSBO(0, sizeof(uint32_t) * resolution.width * resolution.height * 1);
					shaders.display.CreateSSBO(1, sizeof(uint32_t) * resolution.width * resolution.height * 4);
					shaders.display.CreateSSBO(4, sizeof(uint32_t) * resolution.width * resolution.height * 1);
					matProj = MatrixPerspective(90 * DEG2RAD, ((double)resolution.width / (double)resolution.height), 0.1, 100000.0);
				}

				if (currentResolutionWindow == i) {
					ImGui::PopStyleColor();
				}
			}
			ImGui::End();

			float debugWidth = 250.0f;
			ImGui::SetNextWindowPos(ImVec2(resolution.width - debugWidth - padding, padding + 180.0f), ImGuiCond_Always);
			ImGui::SetNextWindowSize(ImVec2(debugWidth, resolution.height - 180.0f - (padding * 2)), ImGuiCond_Always);

			ImGui::Begin("Debug Menu");

			ImGui::SliderInt("Edit Size", &editSize, 1, 300);
			ImGui::SliderInt("Water Update Frequency", &world.waterUpdateFrequency, 1, 15);
			CustomToggle("Simulate Water", &world.simulateWater);
			CustomToggle("Batch Water Simulation", &world.batchWater);
			ImGui::SliderInt("Render Distance", &renderDistance, 1, 1000);
			ImGui::SliderFloat("Render Percentage", &viewPort.renderPercentage, 0.1f, 1.0f);
			ImGui::SliderInt("Max Mesh Gen Per Frame", &maxMeshUpdate, 1, 40);
			CustomToggle("Render grass", &graphicsSettings.grassRender);
			CustomToggle("Secondary rays", &graphicsSettings.secondaryRays);
			int oldSampleCount = sampleCount;
			ImGui::SliderInt("Sample Count", &sampleCount, 1, 9);
			if (oldSampleCount != sampleCount) {
				for (int x = 0; x < wx; x++) {
					for (int y = 0; y < wy; y++) {
						for (int z = 0; z < wz; z++) {
							int neighbourId = y * (wx * wz) + z * wx + x;
							if (world.chunks[neighbourId].lod == 0 || world.chunks[neighbourId].lod == 3000 || world.chunks[neighbourId].lod == 32) continue;
							int size = chunkSize / world.chunks[neighbourId].lod;
							if (world.chunkData[neighbourId].voxelCount != 0 &&
								!world.chunkData[neighbourId].skipped &&
								!(world.chunkData[neighbourId].voxelCount >= chunkSize * chunkSize * chunkSize)) {

								world.chunkData[neighbourId].probeMap.ClearTexture(0);
							}

						}
					}
				}
			}
			if (ImGui::Button("Recompile shaders")) {
				shaders.Load();
			}
			CustomToggle("Render Clouds", &graphicsSettings.renderClouds);
			CustomToggle("Raytrace/Rasterize", &viewPort.raytracePrimaryRays);

			ImGui::Separator();
			ImGui::TextColored(ImVec4(1, 1, 0, 1), "Performance Metrics:");
			ImGui::Text("Grass: %.2f ms", grassTimeMs);
			ImGui::Text("Raster: %.2f ms", rasterTimeMs);
			ImGui::Text("Culling: %.2f ms", frustumTimeMs);
			ImGui::Text("Secondary Rays: %.2f ms", secondaryRaysMs);
			ImGui::Text("Simulation Time : %.2f ms", waterMs);
			ImGui::Text("Total Triangles In Scene: %d", world.totalTriangleCount);
			ImGui::Text("Rendered Triangles: %d ", trianglesRendered);
			ImGui::Separator();

			ImGui::End();
			ImGui::Begin("Illumination Menu");
			ImGui::Separator();
			ImGui::TextColored(ImVec4(1, 1, 0, 1), "Global Settings:");
			ImGui::SliderFloat("Diffusion: %d", &world.diffusion, 0, 1);
			ImGui::SliderFloat("Decay: %d", &world.decay, 0, 1);
			ImGui::SliderFloat("Boost: %d", &world.boost, 0, 1);
			if (ImGui::Button("Reset probes: ", { 150,50 })) {
				for (int x = 0; x < wx; x++) {
					for (int y = 0; y < wy; y++) {
						for (int z = 0; z < wz; z++) {
							int neighbourId = y * (wx * wz) + z * wx + x;
							if (world.chunks[neighbourId].lod == 0 || world.chunks[neighbourId].lod == 3000 || world.chunks[neighbourId].lod == 32) continue;
							int size = chunkSize / world.chunks[neighbourId].lod;
							if (world.chunkData[neighbourId].voxelCount != 0 &&
								!world.chunkData[neighbourId].skipped &&
								!(world.chunkData[neighbourId].voxelCount >= chunkSize * chunkSize * chunkSize)) {

								world.chunkData[neighbourId].probeMap.ClearTexture(0);
							}

						}
					}
				}
			}

			ImGui::Separator();
			ImGui::End();
			float paletteWidth = 200.0f;
			float paletteHeight = 200.0f;
			ImGui::SetNextWindowPos(ImVec2(padding, resolution.height - paletteHeight - padding), ImGuiCond_Always);
			ImGui::SetNextWindowSize(ImVec2(paletteWidth, paletteHeight), ImGuiCond_Always);

			ImGui::Begin("Color Palette");
			if (ImGui::BeginChild("PaletteScroll", ImVec2(0, 100), true)) {
				float buttonSize = 20.0f;
				float windowWidth = ImGui::GetContentRegionAvail().x;
				int buttonsPerRow = (int)(windowWidth / (buttonSize + ImGui::GetStyle().ItemSpacing.x));
				for (int i = 0; i < palette.size(); ++i) {
					ImVec4 color = {
						palette[i].r / 255.0f,
						palette[i].g / 255.0f,
						palette[i].b / 255.0f,
						palette[i].a / 255.0f
					};
					std::string label = "##" + std::to_string(i);
					if (selectedColorIndex == i) {
						ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1, 1, 1, 1));
					}

					if (ImGui::ColorButton(label.c_str(), color, 0, ImVec2(buttonSize, buttonSize))) {
						selectedColorIndex = i + 1;
					}

					if (selectedColorIndex == i) ImGui::PopStyleColor();
					if ((i + 1) % buttonsPerRow != 0) ImGui::SameLine();
				}
			}
			ImGui::EndChild();

			ImGui::Text("Selected Color Index: %d", selectedColorIndex);
			ImGui::End();
		}
		else {
			window.DisableCursor();
		}
		ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_Always);
		ImGui::SetNextWindowBgAlpha(0.35f);
		ImGui::Begin("##fps", nullptr,
			ImGuiWindowFlags_NoDecoration |
			ImGuiWindowFlags_AlwaysAutoResize |
			ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing |
			ImGuiWindowFlags_NoNav |
			ImGuiWindowFlags_NoInputs);
		ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
		ImGui::Text("Frame: %.2f ms", 1000.0f / ImGui::GetIO().Framerate);

		ImGui::End();
		ImGui::Render();
		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
	}
	void MainMenu() {

		ImGuiStyle& style = ImGui::GetStyle();
		style.WindowRounding = 8.0f;
		style.FrameRounding = 6.0f;
		style.GrabRounding = 6.0f;
		style.ItemSpacing = ImVec2(10, 10);
		style.WindowPadding = ImVec2(16, 16);
		Math::Vector2 oldMouse;
		auto DrawBackground = [&](ImDrawList* dl, ImVec2 size) {
			ImU32 top = IM_COL32(20, 24, 34, 255);
			ImU32 bottom = IM_COL32(8, 10, 16, 255);
			dl->AddRectFilledMultiColor(
				ImVec2(0, 0), size,
				top, top, bottom, bottom
			);
			ImVec2 c = ImVec2(size.x * 0.5f, size.y * 0.55f);
			for (int i = 12; i >= 0; --i) {
				float r = size.y * (0.25f + i * 0.05f);
				ImU32 col = IM_COL32(60, 90, 140, (int)(4 * i));
				dl->AddCircle(c, r, col, 96, 2.0f);
			}
			};
		int menuResolutionIndex = 0;
		int worldTypeIndex = 0;
		int worldSize = 0;
		bool running = true;
		bool pregenerate = true;
		bool spawnCritters = false;
		while (running && window.IsOpen()) {
			window.EnableCursor();
			oldMouse = window.GetMousePos();

			ImGui_ImplOpenGL3_NewFrame();
			ImGui_ImplGlfw_NewFrame();
			ImGui::NewFrame();

			ImGuiIO& io = ImGui::GetIO();
			ImVec2 screen = ImGui::GetIO().DisplaySize;
			ImGui::SetNextWindowPos(ImVec2(0, 0));
			ImGui::SetNextWindowSize(screen);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
			ImGui::Begin("##bg", nullptr,
				ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
				ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
				ImGuiWindowFlags_NoBringToFrontOnFocus);
			DrawBackground(ImGui::GetWindowDrawList(), screen);
			ImGui::End();
			ImGui::PopStyleVar();

			const float menuW = 420.0f;
			ImGui::SetNextWindowPos(
				ImVec2(screen.x * 0.5f - menuW * 0.5f, screen.y * 0.20f),
				ImGuiCond_Always);
			ImGui::SetNextWindowSize(ImVec2(menuW, 0), ImGuiCond_Always);
			ImGui::Begin("Voxel Engine", nullptr,
				ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
				ImGuiWindowFlags_NoCollapse);

			ImGui::TextColored(ImVec4(0.6f, 0.85f, 1.0f, 1.0f), "Voxel Engine");
			ImGui::Separator();

			ImGui::Text("World Size");
			const char* worldSizes[] = { "10x10", "50x50", "100x100", "200x200", "300x300" };
			for (int i = 0; i < 4; ++i) {
				bool selected = (worldSize == i);
				char label[128];
				snprintf(label, sizeof(label), "%s",
					worldSizes[i]);

				if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.55f, 0.9f, 1.0f));
				if (ImGui::Button(label, ImVec2(-1, 0))) {
					worldSize = i;
				}
				if (ImGui::IsItemHovered() && pregenerate) {
					if (i > 2) {
						ImGui::SetTooltip("Very large worlds aren't recommended to be pre-generated");

					}
				}
				if (selected) ImGui::PopStyleColor();
			}


			ImGui::Spacing();
			ImGui::Text("Resolution");
			const char* resNames[] = { "Low", "Medium", "High", "Ultra", "Native" };
			for (int i = 0; i < 5; ++i) {
				bool selected = (menuResolutionIndex == i);
				char label[128];
				snprintf(label, sizeof(label), "%s  (%dx%d)",
					resNames[i],
					graphicsSettings.resolutions[i].width,
					graphicsSettings.resolutions[i].height);

				if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.55f, 0.9f, 1.0f));
				if (ImGui::Button(label, ImVec2(-1, 0))) {
					menuResolutionIndex = i;
				}

				if (selected) ImGui::PopStyleColor();
			}

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::Spacing();

			if (ImGui::CollapsingHeader("Advanced")) {
				ImGui::Indent();

				ImGui::Checkbox("Pregenerate World", &pregenerate);
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("Generate all chunks during loading before the game starts.\n");
				}
				ImGui::Checkbox("Spawn Critters", &spawnCritters);
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("Currently it's just debug flies.\n");
				}
				ImGui::Checkbox("Spawn Animated Objects", &spawnAnimatedObjects);
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("Things like trees with changing animations, however they are debug and aren't necessarily what you expect.\n");
				}
				ImGui::Checkbox("Simulate Water", &world.waterSimulationEnabled);
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("Currently not recommended for weaker systems.\n");
				}
				ImGui::SliderInt("Water Resolution: ", &world.waterResolution, 1, 4);
				ImGui::Checkbox("Rasterize/Raytrace", &viewPort.raytracePrimaryRays);
				ImGui::Unindent();
				ImGui::Spacing();
			}


			ImGui::Spacing();
			ImGui::Text("World Type");
			const char* typeNames[] = { "Mountains", "Savanna", "Desert", "Ocean" };
			for (int i = 0; i < 4; ++i) {
				bool selected = (worldTypeIndex == i);

				if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.55f, 0.9f, 1.0f));
				if (ImGui::Button(typeNames[i], ImVec2(-1, 0))) {
					worldTypeIndex = i;
					switch (i) {
					case 0:
						world.selectedType = MOUNTAIN;
						break;
					case 1:
						world.selectedType = SAVANNA;
						break;
					case 2:
						world.selectedType = DESERT;
						break;
					case 3:
						world.selectedType = OCEAN;
						break;
					}

				}
				if (selected) ImGui::PopStyleColor();
			}

			ImGui::Spacing();
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.65f, 0.25f, 1.0f));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.80f, 0.30f, 1.0f));
			if (ImGui::Button("Play", ImVec2(-1, 40))) {
				running = false;
				switch (worldSize) {
				case 0:
					wx = 10;
					wz = 10;
					break;
				case 1:
					wx = 50;
					wz = 50;
					break;
				case 2:
					wx = 100;
					wz = 100;
					break;
				case 3:
					wx = 200;
					wz = 200;
					break;
				case 4:
					wx = 300;
					wz = 300;
					break;
				}

				particleRenderer.Create();
				
				particleRenderer.particles[0].targetPosition.x = wx * 16;
				particleRenderer.particles[0].targetPosition.z = wz * 16;
				particleRenderer.particles[0].targetPosition.y = 200;
				if (spawnCritters) {
					for (int i = 0; i < 10000; i++) {
						particleRenderer.PushRenderParticle({ (float)GetRandomValue(wx * 16 + 32, wx * 16 - 32),300,(float)GetRandomValue(wx * 16 + 32, wx * 16 - 32) }, { 255,255,255,255 }, ExampleUpdate);
						particleRenderer.particles[i].targetPosition.x = wx * 16;
						particleRenderer.particles[i].targetPosition.z = wz * 16;
						particleRenderer.particles[i].targetPosition.y = 300;

					}

				}

				currentResolutionWindow = menuResolutionIndex;
				resolution.width = graphicsSettings.resolutions[currentResolutionWindow].width;
				resolution.height = graphicsSettings.resolutions[currentResolutionWindow].height;
				window.Resize(resolution.width, resolution.height);
				world.Setup();
				viewPort.camera.position = { (double)wx * chunkSize / 2,200,(double)wz * chunkSize / 2 };
				world.waterSimulationBatch = (Math::IVector3*)MemAlloc(wx * wy * wz * sizeof(Math::IVector3));
				world.chunks = (Chunk*)MemAlloc(wx * wz * wy * sizeof(Chunk));
				shaders.display.CreateSSBO(0, sizeof(uint32_t) * resolution.width * resolution.height * 1);
				shaders.display.CreateSSBO(1, sizeof(uint32_t) * resolution.width * resolution.height * 4);
				shaders.display.CreateSSBO(4, sizeof(uint32_t) * resolution.width * resolution.height * 1);

				shaders.display.CreateSSBO(11, wx * wy * wz * sizeof(int) * 2);
				world.containsFluids = (int*)MemAlloc(wx * wz * wy * sizeof(int) * 2);
				for (int i = 0; i < wx * wz * wy; i++) world.containsFluids[i] = 1;
				if (pregenerate) {
					Run(true);
				}
				else {
					Run();
				}

			}

			ImGui::PopStyleColor(2);

			if (ImGui::Button("Quit", ImVec2(-1, 30))) {
				running = false;
			}

			ImGui::End();

			window.Clear();
			ImGui::Render();
			ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
			window.UpdateBuffer();
		}
	}
	void PreGenerateFullDebug(int setLod = 0) {
		START_TIMER(data_gen)
			for (int nx = 0; nx < wx; nx++) {
				for (int nz = 0; nz < wz; nz++) {
					world.array[nx][nz] = true;
				}
			}
#pragma omp for collapse(2)
		for (int nx = 0; nx < wx; nx++) {
			for (int nz = 0; nz < wz; nz++) {
				float dist = Vector2Distance({ (float)nx * chunkSize + chunkSize / 2,(float)nz * chunkSize + chunkSize / 2 }, { float(viewPort.camera.position.x),float(viewPort.camera.position.z) });
				bool grass = false;

				int lod = 1;
				if (dist > 960) lod = 2;
				if (dist > 960 * 2) lod = 4;
				if (dist > 960 * 4) lod = 8;
				if (dist > 960 * 8) lod = 16;
				if (dist > 960 * 12) lod = 32;
				if (lod == 1) grass = true;

				GenerationData gen;
				gen.GenerateMountains(nx, nz);
				gen.highestChunkY += 3;
				for (int y = 0; y < wy; y++) {
					world.chunkData[y * (wx * wz) + nz * wx + nx].lod = 0;
				}
				for (int y = gen.lowestChunkY; y < gen.highestChunkY && y < wy; y++) {
					world.chunks[y * (wx * wz) + nz * wx + nx].GeneratePerType(world.selectedType, &world.chunkData[y * (wx * wz) + nz * wx + nx], gen, nx, y, nz, lod, grass);
				};

				int base = 0;
				int cy = gen.highestChunkY - 2;

				auto spawnObject = [&](int dx, int dy, int dz, int object) {

					if (!spawnAnimatedObjects) {
						StructureDataHolder* tree = structureManager.structureList[object].GetRandomVariant();
						uint8_t* positions = tree->positions;
						uint16_t* values = tree->values;
						for (int i = 0; i < tree->voxelCount; i++) {

							int x = positions[i * 3 + 0];
							int y = positions[i * 3 + 1];
							int z = positions[i * 3 + 2];
							uint16_t type = values[i];
							SET_VOXEL(dx + x, dy + y, dz + z, type);
						}

					}
					else {
						StructureDataHolder* tree = structureManager.structureList[object].GetRandomVariant();
						uint8_t* positions = tree->positions;
						uint16_t* values = tree->values;
						for (int i = 0; i < tree->voxelCount; i++) {

							int x = positions[i * 3 + 0];
							int y = positions[i * 3 + 1];
							int z = positions[i * 3 + 2];
							uint16_t type = values[i];
							SET_VOXEL(dx + x, dy + y, dz + z, 254);
						}

						AnimatedObject ao({ (float)dx + nx * 32,(float)dy + 16,(float)dz + nz * 32 }, 0);

						world.animatedObjects.push_back(ao);
					}
					};
				if (world.selectedType == MOUNTAIN) {
					for (int i = 0; i < Math::GetRandomValueStreamlinedFast(0, 4); i++) {
						int dx = Math::GetRandomValueStreamlinedFast(10, 20);
						int dz = Math::GetRandomValueStreamlinedFast(10, 20);
						int baseY = gen.heightMap[dx + dz * chunkSize];
						if (baseY > 250) continue;

						spawnObject(dx, baseY, dz, 0);
					}
				}
				for (int y = 0; y < gen.lowestChunkY; y++) {
					world.handle.handle[y * (wx * wz) + nz * wx + nx].lod = 32;
					world.handle.handle[y * (wx * wz) + nz * wx + nx].filled = 1;
				}
				for (int y = gen.lowestChunkY; y < gen.highestChunkY && y < wy; y++) {
					if (!world.chunkData[y * (wx * wz) + nz * wx + nx].skipped) {
						if (!world.chunks[y * (wx * wz) + nz * wx + nx].generatedAtLod) world.chunks[y * (wx * wz) + nz * wx + nx].GenerateLod(&world.chunkData[y * (wx * wz) + nz * wx + nx], nx, y, nz);
						if (!world.chunkData[y * (wx * wz) + nz * wx + nx].shortenedData) world.chunks[y * (wx * wz) + nz * wx + nx].Compress(&world.chunkData[y * (wx * wz) + nz * wx + nx]);
					}

				};

				world.setLod[nx][nz] = lod;
				free(gen.heightMap);
			}
		}

		int maxCount = wx * wy * wz;
		Anubis::GPUONLYByteMap** byteMapBatch = new Anubis::GPUONLYByteMap * [maxCount];
		uint8_t** byteMapData = new uint8_t * [maxCount];
		Math::IVector3* byteMapSizes = new Math::IVector3[maxCount];
		int* byteMapChunkIds = new int[maxCount];
		int byteMapCount = 0;

		Anubis::GPUONLYShortMap** shortMapBatch = new Anubis::GPUONLYShortMap * [maxCount];
		uint16_t** shortMapData = new uint16_t * [maxCount];
		Math::IVector3* shortMapSizes = new Math::IVector3[maxCount];
		int* shortMapChunkIds = new int[maxCount];
		int shortMapCount = 0;
		uint8_t* preset = (uint8_t*)MemAlloc((16 / world.waterResolution) * (32 / world.waterResolution) * (32 / world.waterResolution));
		for (int i = 0; i < (16 / world.waterResolution) * (32 / world.waterResolution) * (32 / world.waterResolution); i++) preset[i] = 0;
		for (int x = 0; x < (16 / world.waterResolution); x++) {
			for (int z = 0; z < 32 / world.waterResolution; z++) {
				int k = 24 / world.waterResolution;
				for (int y = -4 / world.waterResolution; y < 4 / world.waterResolution; y++) preset[(x)+(y + k) * (16 / world.waterResolution) + (z) * (16 / world.waterResolution) * (32 / world.waterResolution)] |= (1 << 4);
			}
		}

		if (world.waterSimulationEnabled) {
			if (world.selectedType == MOUNTAIN) {

				uint8_t* preset = (uint8_t*)MemAlloc((16 / world.waterResolution) * (32 / world.waterResolution) * (32 / world.waterResolution));
				for (int i = 0; i < (16 / world.waterResolution) * (32 / world.waterResolution) * (32 / world.waterResolution); i++) preset[i] = 0;
				for (int x = 0; x < (16 / world.waterResolution); x++) {
					for (int z = 0; z < 32 / world.waterResolution; z++) {
						int k = 24 / world.waterResolution;
						for (int y = -4 / world.waterResolution; y < 4 / world.waterResolution; y++) preset[(x)+(y + k) * (16 / world.waterResolution) + (z) * (16 / world.waterResolution) * (32 / world.waterResolution)] |= (1 << 4);
					}
				}

				int fluidChunks = 0;
				for (int nx = 0; nx < wx; nx++) {
					std::cout << nx << "\n";
					for (int nz = 0; nz < wz; nz++) {
						int lod = world.setLod[nx][nz];
						for (int ny = 0; ny < wy; ny++) {

							int id = ny * (wx * wz) + nz * wx + nx;
							if (world.chunkData[id].lod != 32 && !world.chunkData[id].skipped) { //since lod 32 works as a fully filled chunk
								// 4 bits per voxel
								// 0 - 
								// 0 - 2 bits for ids, AIR, WATER, SAND, that's for sure
								// 0 - direction set to left or right
								// 0 - direction set to forward of back
								world.chunkData[id].waterMap.Clear({ 32 / 2 / world.waterResolution / lod ,32 / world.waterResolution / lod ,32 / world.waterResolution / lod });
								world.chunkData[id].waterMap.Upload(preset);
								world.chunkData[id].waterMap.GetBindlessHandle();
								world.handle.handle[id].waterHandle = world.chunkData[id].waterMap.handle;
							}
						}

					}
				}
				free(preset);
			}
			else if (world.selectedType == OCEAN) {

				uint8_t* preset = (uint8_t*)MemAlloc((16 / world.waterResolution) * (32 / world.waterResolution) * (32 / world.waterResolution));
				for (int i = 0; i < (16 / world.waterResolution) * (32 / world.waterResolution) * (32 / world.waterResolution); i++) preset[i] = 0;
				for (int x = 0; x < (16 / world.waterResolution); x++) {
					for (int z = 0; z < 32 / world.waterResolution; z++) {
						int k = 24 / world.waterResolution;
						for (int y = -8 / world.waterResolution; y < 8 / world.waterResolution; y++) {
							preset[(x)+(y + k) * (16 / world.waterResolution) + (z) * (16 / world.waterResolution) * (32 / world.waterResolution)] |= (1 << 4);
							preset[(x)+(y + 1 + k) * (16 / world.waterResolution) + (z) * (16 / world.waterResolution) * (32 / world.waterResolution)] |= (1 << 4);
						}
					}
				}

				int fluidChunks = 0;
				for (int nx = 0; nx < wx; nx++) {
					for (int nz = 0; nz < wz; nz++) {
						if (world.setLod[nx][nz] == 1) {
							for (int ny = 0; ny < wy; ny++) {

								int id = ny * (wx * wz) + nz * wx + nx;
								if (world.chunkData[id].lod != 32 && !world.chunkData[id].skipped) { //since lod 32 works as a fully filled chunk
									// 4 bits per voxel
									// 0 - set or not set
									// 0 - direction set to left
									// 0 - direction set to right
									// 0 - direction set to up
									// 0 - direction set to down
									world.chunkData[id].waterMap.Clear({ 32 / 2 / world.waterResolution,32 / world.waterResolution,32 / world.waterResolution });
									world.chunkData[id].waterMap.Upload(preset);
									world.chunkData[id].waterMap.GetBindlessHandle();
									world.handle.handle[id].waterHandle = world.chunkData[id].waterMap.handle;
								}
							}
						}

					}
				}
				free(preset);
			}
		}
		END_TIMER(data_gen)
			START_TIMER(upload)


		for (int nx = 0; nx < wx; nx++) {
			for (int nz = 0; nz < wz; nz++) {
				for (int ny = 0; ny < wy; ny++) {

					int neighbourId = ny * (wx * wz) + nz * wx + nx;
					if (world.chunks[neighbourId].lod == 0 || world.chunks[neighbourId].lod == 3000 || world.chunks[neighbourId].lod == 32) continue;

					int size = chunkSize / world.chunks[neighbourId].lod;

					if (world.chunkData[neighbourId].voxelCount != 0 &&
						!world.chunkData[neighbourId].skipped &&
						!(world.chunkData[neighbourId].voxelCount >= chunkSize * chunkSize * chunkSize)) {

						world.chunkData[neighbourId].probeMap.Clear({ size,size,size });
						world.chunkData[neighbourId].probeMap.Upload(0);
						world.chunkData[neighbourId].probeMap.GetBindlessHandle();
						world.handle.handle[neighbourId].lightStorageHandle = world.chunkData[neighbourId].probeMap.handle;

						world.chunkData[neighbourId].probeMapB.Clear({ size,size,size });
						world.chunkData[neighbourId].probeMapB.Upload(0);
						world.chunkData[neighbourId].probeMapB.GetBindlessHandle();
						world.handle.handle[neighbourId].lightStorageHandleB = world.chunkData[neighbourId].probeMapB.handle;

						if (world.chunkData[neighbourId].shortenedData) {
							auto& map = world.chunkData[neighbourId].fluidByteMap;
							map.Clear({ size, size, size });

							byteMapBatch[byteMapCount] = &map;
							byteMapData[byteMapCount] = world.chunkData[neighbourId].compressedTerrain;
							byteMapSizes[byteMapCount] = { size, size, size };
							byteMapChunkIds[byteMapCount] = neighbourId;
							byteMapCount++;
						}
						else {
							auto& map = world.chunkData[neighbourId].fluidShortMap;
							map.Clear({ size, size, size });

							shortMapBatch[shortMapCount] = &map;
							shortMapData[shortMapCount] = world.chunks[neighbourId].DecompressChunk(&world.chunkData[neighbourId]);
							shortMapSizes[shortMapCount] = { size, size, size };
							shortMapChunkIds[shortMapCount] = neighbourId;
							shortMapCount++;
						}
					}
				}
			}
		}

		if (byteMapCount > 0) {
			UploadByteMaps(byteMapBatch, byteMapData, byteMapSizes, byteMapCount);

			for (int i = 0; i < byteMapCount; i++) {
				byteMapBatch[i]->GetBindlessHandle();

				int id = byteMapChunkIds[i];
				world.handle.handle[id].handle = byteMapBatch[i]->handle;
				world.handle.handle[id].lod = world.chunkData[id].lod;
			}
		}

		if (shortMapCount > 0) {
			UploadShortMaps(shortMapBatch, shortMapData, shortMapSizes, shortMapCount);

			for (int i = 0; i < shortMapCount; i++) {
				shortMapBatch[i]->GetBindlessHandle();

				int id = shortMapChunkIds[i];
				world.handle.handle[id].handle = shortMapBatch[i]->handle;
				world.handle.handle[id].lod = world.chunkData[id].lod;

				free(shortMapData[i]);
			}
		}

		delete[] byteMapChunkIds;
		delete[] shortMapChunkIds;
		delete[] byteMapBatch;
		delete[] shortMapBatch;
		delete[] shortMapSizes;
		delete[] byteMapSizes;
		//free(preset);
		END_TIMER(upload)
			shaders.display.UpdateSSBO(3, &world.handle, sizeof(world.handle), 0);
		world.RecalculateParticlesFullDebug(&shaders);
		PreCalculateMesh();
	}
	void PreCalculateMesh() {
		world.drd = 0;
		Math::IVector3* queue = (Math::IVector3*)MemAlloc(wx * wz * wy * sizeof(Math::IVector3));
		int queueCounter = 0;
		for (int x = 0; x < wx; x++) {
			for (int z = 0; z < wz; z++) {
				if (world.array[x][z]) {
					for (int ny = 0; ny < wy; ny++) {
						int id = ny * (wx * wz) + z * wx + x;
						if (!world.chunkData[id].updated && world.chunkData[id].voxelCount != 0) {
							if (world.chunkData[id].voxelCount != 0 && !world.chunkData[id].skipped && !world.chunks[id].hardwareRasterize) {
								queue[queueCounter] = { world.chunks[id].gx,world.chunks[id].gy,world.chunks[id].gz };
								queueCounter++;
							}
						}
					}
				}

			}
		}
		world.drd = 0;
		for (int i = 0; i < queueCounter; i++) {
			world.softwareRaster[world.drd] = queue[world.drd];
			world.drd++;
			if (world.drd == 1024 * 1024 - 1) {
				world.CallGPUMesh(viewPort.raytracePrimaryRays, &shaders);
				world.drd = 0;
			}
		}
		if (world.drd > 0) {
			world.CallGPUMesh(viewPort.raytracePrimaryRays, &shaders);
			world.drd = 0;
		}
		free(queue);
	}
	void CheckAnimationState() {

		for (int i = 0; i < structureManager.structureCount; i++) {
			if (structureManager.animationUpdateTicks[i] != -1) {
				if (frame % structureManager.animationUpdateTicks[i] == 0) {
					for (auto& t : world.animatedObjects) {
						if (t.objectType == i && !t.staticAnimation) {
							t.Update(frame, &structureManager);
						}
					}
					for (auto& t : world.animatedObjects) {
						if (t.animationFrameUpdated && t.objectType == i) {
							viewPort.SetAnimatedObjectData(&t, &structureManager);
							t.animationFrameUpdated = false;
						}

					}
				}
			}
		}
	}
	void CleanAnimationState() {

		for (int i = 0; i < structureManager.structureCount; i++) {
			if (structureManager.animationUpdateTicks[i] != -1) {
				if (frame % structureManager.animationUpdateTicks[i] == 0) {
					for (auto& t : world.animatedObjects) {
						int x = t.position.x / chunkSize;
						int y = t.position.y / chunkSize;
						int z = t.position.z / chunkSize;

						int chunkId = y * (wx * wz) + z * wx + x;
						if (!world.chunkData[chunkId].skipped && world.chunkData[chunkId].lod != 32 && world.chunkData[chunkId].lod != 0) {
							world.chunkData[chunkId].probeMap.ClearTexture(0);
						}
						if (t.animationFrameUpdated && t.objectType == i) {
							viewPort.ClearAnimatedObjectData(&t, &structureManager);
							t.animationFrameUpdated = false;
						}

					}
				}
			}
		}
	}
	void Run(bool pregenerate = false) {

		std::vector<uint32_t> ColorPallete;
		for (auto t : palette) {
			ColorPallete.push_back(packRGBA8(t.r, t.g, t.b, t.a));
		}
		int offfr = 0;
		Math::Vector2 oldMouse = window.GetMousePos();
		const ImVec4 clearColor = { 0.1f, 0.1f, 0.12f, 1.0f };
		shaders.display.UpdateSSBO(9, 0, sizeof(int), 0);
		if (pregenerate) PreGenerateFullDebug();
		Math::IVector2 oldChunkPos = { viewPort.camera.position.x / chunkSize,viewPort.camera.position.z / chunkSize };
		bool releasedMouseButton = false;
		Math::IVector3 chunksUpdatedThisFrame[100];
		int chunkCount = 0;
		double simulationTime = 0;
		Anubis::GpuTimer waterSimulation;
		world.lightSources.push_back({ wx / 2,200 / chunkSize,wz / 2 });
		world.lightSourceEmissiveStrength.push_back(50);
		world.lightSources.push_back({ 0,200 / chunkSize,wz / 2 });
		world.lightSourceEmissiveStrength.push_back(75);
		int r = 0;
		for (auto t : world.lightSources) {

			const int h = chunkSize / 2;

			const int R = (world.lightSourceEmissiveStrength[r] + chunkSize - 1) / chunkSize + 1;

			const int x0 = std::max(0, t.x - R), x1 = std::min(wx - 1, t.x + R);
			const int y0 = std::max(0, t.y - R), y1 = std::min(wy - 1, t.y + R);
			const int z0 = std::max(0, t.z - R), z1 = std::min(wz - 1, t.z + R);
			std::cout << x0 << " " << y0 << " " << z0 << " " << x1 << " " << y1 << " " << z1 << "\n";

			AllocateData(x0, y0, z0, x1, y1, z1, &world);

			world.chunkData[t.y * (wx * wz) + t.z * wx + t.x].emissive[IDX(h, h, h, chunkSize)] = world.lightSourceEmissiveStrength[r];
			world.chunkData[t.y * (wx * wz) + t.z * wx + t.x].gridA[IDX(h, h, h, chunkSize)] = world.lightSourceEmissiveStrength[r];
			InitializeBitmap(x0, y0, z0, x1, y1, z1, &world);
			r++;
		}
		int iterationStep = 0;

		
		while (window.IsOpen()) {
			if (frame % 4==0 ) {
				int r = 0;
				for (auto t : world.lightSources) {
					if (iterationStep < world.lightSourceEmissiveStrength[r]) {
						UpdateGIAll(&world, world.diffusion, world.decay, iterationStep, t.x, t.y, t.z);
					}
					r++;
				}
				iterationStep++;
				int nonzero = 0;
				for (int x = 0; x < wx; x++) {
					for (int y = 0; y < wy; y++) {
						for (int z = 0; z < wz; z++) {
							int neighbourId = y * (wx * wz) + z * wx + x;
							if (world.chunks[neighbourId].lod == 0 || world.chunks[neighbourId].lod == 3000 || world.chunks[neighbourId].lod == 32) continue;
							int size = chunkSize / world.chunks[neighbourId].lod;
							if (world.chunkData[neighbourId].probeMap.uploaded && world.chunkData[neighbourId].probeData) {
								world.chunkData[neighbourId].probeMap.ReuploadContents(world.chunkData[neighbourId].gridA);
							}

						}
					}
				}
				std::cout << "Non zero: " << nonzero << "\n";
			}
			std::cout << viewPort.camera.position.x << " " << viewPort.camera.position.y << " " << viewPort.camera.position.z << "\n";
			double frameStart = glfwGetTime();
			int zero = 0;
			int* p_triangleCounter = (int*)shaders.display.ssboPointers[5];
			*p_triangleCounter = 0;
			if (!menuOpen) {
				viewPort.camera.UpdateFREE(window.GetMousePos(), oldMouse, window);
			}

			if (world.simulateWater) {
				waterSimulation.Start();
				world.SimulateFluidObjects(&shaders, viewPort.camera);
				simulationTime = waterSimulation.Stop();

			}
			Vector3 tag = { (float)viewPort.camera.target.x ,(float)viewPort.camera.target.y,(float)viewPort.camera.target.z };
			Vector3 pos = { (float)viewPort.camera.position.x ,(float)viewPort.camera.position.y,(float)viewPort.camera.position.z };

			Vector3 forward = Vector3Normalize(Vector3Subtract(tag, pos));
			window.Clear();
			oldMouse = window.GetMousePos();
			Matrix matView = MatrixLookAt(pos, tag, { 0,1,0 });
			viewPort.HizBuilder(resolution, frame);
			int renderedChunks = 0;
			Anubis::GpuTimer frustum;
			Anubis::GpuTimer timerFrustum;
			Anubis::GpuTimer secondaryRays;
			timerFrustum.Start();

			frustum.Start();
			if (world.totalMeshletCount > 0) {
				viewPort.FrustumCull(matView, pos, forward, world.totalMeshletCount);
			}

			glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT | GL_CLIENT_MAPPED_BUFFER_BARRIER_BIT);
			double frustumTimeMs = timerFrustum.Stop(); // This will block until culling is done

			GLsync fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
			glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000);
			glDeleteSync(fence);
			int triangleCount = *p_triangleCounter;
			Math::Vector3 pp[2] = { viewPort.camera.target,{wx * 32,150,wy * 32} };
			double rasterTimeMs;
			int trianglesRendered = 0;
			Anubis::GpuTimer raster;
			raster.Start();

			viewPort.RasterizeMeshes(matView, pos, forward, ColorPallete, frame, triangleCount, resolution, true, world.waterResolution);
			trianglesRendered = triangleCount;
			rasterTimeMs = raster.Stop();
			AnimatedObject objects[maxAnimationBatch];
			int objectQueue = 0;
			for (int t = 0; t < world.animatedObjects.size(); t++) {
				objects[objectQueue] = world.animatedObjects[t];
				objectQueue++;
				if (objectQueue >= maxAnimationBatch) {
					viewPort.RenderAnimatedObject(matView, objects, objectQueue, pos, forward, frame, ColorPallete, resolution, &structureManager);

					objectQueue = 0;
				}
			}

			if (objectQueue >= 0) {
				viewPort.RenderAnimatedObject(matView, objects, objectQueue, pos, forward, frame, ColorPallete, resolution, &structureManager);

				objectQueue = 0;
			}
			CheckAnimationState();
			Anubis::GpuTimer grassT;
			grassT.Start();
			if (graphicsSettings.grassRender && world.grass > 0) {
				viewPort.RenderGrass(matView, pos, forward, frame, resolution, world.grass);
			}

			viewPort.raytraceSecondaryRays = graphicsSettings.secondaryRays;
			secondaryRays.Start();
			viewPort.SecondaryRays(sampleCount, matView, pos, forward, ColorPallete, frame, timeSpeed, resolution, &world);
			auto secondaryRaysMs = secondaryRays.Stop();
			if (graphicsSettings.renderClouds) {
				viewPort.RenderClouds(matView, frame, pos, forward, resolution, timeSpeed);
			}
			CleanAnimationState();
			auto grassTimeMs = grassT.Stop();
			START_TIMER(physicsAllocator)

				START_TIMER(chunkAllocator)

				Math::IVector2 currentChunkPos = { int(viewPort.camera.position.x / chunkSize),int(viewPort.camera.position.z / chunkSize) };
			if (oldChunkPos.x != currentChunkPos.x || oldChunkPos.y != currentChunkPos.y) {
				int lodchanged = 0;

				for (int x = 0; x < wx; x++) {
					for (int z = 0; z < wz; z++) {

						int lod = 1;
						float dist = Vector2Distance({ (float)x * chunkSize + chunkSize / 2,(float)z * chunkSize + chunkSize / 2 }, { float(viewPort.camera.position.x),float(viewPort.camera.position.z) });

						if (dist > 960) lod = 2;
						if (dist > 960 * 2) lod = 4;
						if (dist > 960 * 4) lod = 8;
						if (dist > 960 * 8) lod = 16;
						if (dist > 960 * 12) lod = 32;
						if (world.setLod[x][z] != lod && lodchanged < 10) {
							world.SetLODChunks(x, z, lod, viewPort.camera, &shaders);
							for (int y = 0; y < wy; y++) {
								int neighbourId = y * (wx * wz) + z * wx + x;
								if (world.chunkData[neighbourId].voxelCount != 0) world.uploadChunkSSBO(neighbourId, &shaders);

							}
							lodchanged++;
						}

					}
				}

			}
			oldChunkPos = currentChunkPos;
			world.drd = 0;
			Vector3 rayCastPos = pos;
			bool hitDeadEnd = false;
			for (int i = 0; i < 100; i++) {
				rayCastPos.x += forward.x * 2;
				rayCastPos.y += forward.y * 2;
				rayCastPos.z += forward.z * 2;
				int x = rayCastPos.x / chunkSize;
				int y = rayCastPos.y / chunkSize;
				int z = rayCastPos.z / chunkSize;

				int id = y * (wx * wz) + z * wx + x;
				if (rayCastPos.x >= 0 && rayCastPos.y >= 0 && rayCastPos.z >= 0 && rayCastPos.x < wx * chunkSize && rayCastPos.y < wy * chunkSize && rayCastPos.z < wz * chunkSize) {
					if (world.chunks[id].lod != 0) {
						if (world.chunks[id].ReadVoxel(&world.chunkData[id], (int)rayCastPos.x % (chunkSize / world.chunks[id].lod), (int)rayCastPos.y % (chunkSize / world.chunks[id].lod), (int)rayCastPos.z % (chunkSize / world.chunks[id].lod)) != 0) {
							hitDeadEnd = true;
							break;
						}
					}

				}
				else break;
			}
			if (!hitDeadEnd) {
				rayCastPos = { pos.x + forward.x * 5,pos.y + forward.y * 5,pos.z + forward.z * 5 };
			}
			if (window.GetMouseButtonPressed(1)) {
				Vector3 ppp = rayCastPos;

				bool doneChanges = false;
				bool allocatedThisRun = false;
				for (int dx = 0; dx < editSize; dx++) {
					for (int dy = 0; dy < editSize; dy++) {
						for (int dz = 0; dz < editSize; dz++) {

							Vector3 pp = ppp;
							pp.x += dx;
							pp.y += dy;
							pp.z += dz;

							int x = pp.x / chunkSize;
							int y = pp.y / chunkSize;
							int z = pp.z / chunkSize;

							int id = y * (wx * wz) + z * wx + x;

							if (id >= wx * wy * wz || id < 0) continue;
							if (world.chunks[id].lod == 1) {
								world.chunkData[id].waterMap.ChangePixel((int)pp.x % 16, (int)pp.y % 32, (int)pp.z % 32, 0b10001000);
							}

						}
					}
				}
			}
			if (!viewPort.raytracePrimaryRays) {

				if (window.GetMouseButtonPressed(0) && !menuOpen && selectedColorIndex >= 0) {

					Vector3 ppp = rayCastPos;

					bool doneChanges = false;
					bool allocatedThisRun = false;
					for (int dx = 0; dx < editSize; dx++) {
						for (int dy = 0; dy < editSize; dy++) {
							for (int dz = 0; dz < editSize; dz++) {

								Vector3 pp = ppp;
								pp.x += dx;
								pp.y += dy;
								pp.z += dz;

								int x = pp.x / chunkSize;
								int y = pp.y / chunkSize;
								int z = pp.z / chunkSize;

								int id = y * (wx * wz) + z * wx + x;

								if (id >= wx * wy * wz || id < 0) continue;
								if (world.chunks[id].lod == 0 || world.chunks[id].voxelCount == 0 || world.chunkData[id].skipped || world.chunks[id].lod == 32) {
									world.chunkData[id].skipped = false;

									world.chunks[id].gx = x;
									world.chunks[id].gy = y;
									world.chunks[id].gz = z;
									world.chunks[id].lod = 1;
									world.chunks[id].size = chunkSize / world.chunks[id].lod;
									world.chunkData[id].lod = 1;
									world.chunkData[id].compressedTerrain = (uint8_t*)MemAlloc(chunkSize * chunkSize * chunkSize * sizeof(uint8_t));
									world.chunkData[id].shortenedData = true;
									int kx = int(fabs(pp.x)) % chunkSize;
									int ky = int(fabs(pp.y)) % chunkSize;
									int kz = int(fabs(pp.z)) % chunkSize;
									int blockid = kx + ky * chunkSize + kz * chunkSize * chunkSize;
									world.chunkData[id].compressedTerrain[blockid] = selectedColorIndex;
									int size = chunkSize / world.chunks[id].lod;
									world.chunkData[id].probeMap.Clear({ size,size,size });
									world.chunkData[id].probeMap.Upload(0);
									world.chunkData[id].probeMap.GetBindlessHandle();
									world.handle.handle[id].lightStorageHandle = world.chunkData[id].probeMap.handle;

									world.chunkData[id].fluidByteMap.Clear({ size,size,size });
									world.chunkData[id].fluidByteMap.Upload(world.chunkData[id].compressedTerrain);
									world.chunkData[id].fluidByteMap.GetBindlessHandle();
									world.handle.handle[id].handle = world.chunkData[id].fluidByteMap.handle;

									allocatedThisRun = true;
									world.handle.handle[id].lod = world.chunkData[id].lod;
									for (int dx = -1; dx <= 1; dx++) {
										for (int dy = -1; dy <= 1; dy++) {
											for (int dz = -1; dz <= 1; dz++) {

												bool inGen = false;

												for (int d = 0; d < chunkCount; d++) {
													if (chunksUpdatedThisFrame[d].x == x + dx && chunksUpdatedThisFrame[d].y == y + dy && chunksUpdatedThisFrame[d].z == z + dz) {
														inGen = true;
													}
												}
												if (!inGen) {
													chunksUpdatedThisFrame[chunkCount] = { x + dx,y + dy,z + dz };
													chunkCount++;
												}
											}
										}
									}
								}
								if (world.chunks[id].lod == 1 && world.chunkData[id].lod == 1) {
									if (world.chunks[id].ReadVoxel(&world.chunkData[id], int(fabs(pp.x)) % chunkSize, int(fabs(pp.y)) % chunkSize, int(fabs(pp.z)) % chunkSize) == 0) {
										world.chunks[id].SetTerrain(&world.chunkData[id], int(fabs(pp.x)) % chunkSize, int(fabs(pp.y)) % chunkSize, int(fabs(pp.z)) % chunkSize, selectedColorIndex);
										doneChanges = true;
									}
									for (int dx = -1; dx <= 1; dx++) {
										for (int dy = -1; dy <= 1; dy++) {
											for (int dz = -1; dz <= 1; dz++) {
												bool inGen = false;
												for (int d = 0; d < chunkCount; d++) {
													if (chunksUpdatedThisFrame[d].x == x + dx && chunksUpdatedThisFrame[d].y == y + dy && chunksUpdatedThisFrame[d].z == z + dz) {
														inGen = true;
													}
												}
												if (!inGen) {
													chunksUpdatedThisFrame[chunkCount] = { x + dx,y + dy,z + dz };
													chunkCount++;
												}
											}
										}
									}
								}

							}
						}
					}
					releasedMouseButton = true;
				}
				if (!window.GetMouseButtonPressed(0) && releasedMouseButton) {

					if (chunkCount > 0) {
						for (int i = 0; i < chunkCount; i++) {
							int dx = chunksUpdatedThisFrame[i].x;
							int dy = chunksUpdatedThisFrame[i].y;
							int dz = chunksUpdatedThisFrame[i].z;
							int id = dy * (wx * wz) + dz * wx + dx;
							if (world.chunks[id].lod != 0 && !world.chunks[id].hardwareRasterize) {
								world.ChunkDeleteMeshData(dx, dy, dz, &shaders);
								world.softwareRaster[world.drd].x = world.chunks[id].gx;
								world.softwareRaster[world.drd].y = world.chunks[id].gy;
								world.softwareRaster[world.drd].z = world.chunks[id].gz;
								world.drd++;
								world.uploadChunkSSBO(id, &shaders);

							}
						}
						chunkCount = 0;
					}
					releasedMouseButton = false;


				}
			}
			else if (window.GetMouseButtonPressed(0) && selectedColorIndex > 0) {

				Vector3 ppp = rayCastPos;

				bool doneChanges = false;
				bool allocatedThisRun = false;
				for (int dx = 0; dx < editSize; dx++) {
					for (int dy = 0; dy < editSize; dy++) {
						for (int dz = 0; dz < editSize; dz++) {

							Vector3 pp = ppp;
							pp.x += dx;
							pp.y += dy;
							pp.z += dz;

							int x = pp.x / chunkSize;
							int y = pp.y / chunkSize;
							int z = pp.z / chunkSize;

							int id = y * (wx * wz) + z * wx + x;

							if (id >= wx * wy * wz || id < 0) continue;
							if (world.chunks[id].lod == 0 || world.chunks[id].voxelCount == 0 || world.chunkData[id].skipped) {
								world.chunkData[id].skipped = false;
								world.chunks[id].gx = x;
								world.chunks[id].gy = y;
								world.chunks[id].gz = z;
								world.chunks[id].lod = 1;
								world.chunks[id].size = chunkSize / world.chunks[id].lod;
								world.chunkData[id].lod = 1;
								world.chunkData[id].terrain = (uint16_t*)MemAlloc(chunkSize * chunkSize * chunkSize * sizeof(uint16_t));
								for (int i = 0; i < chunkSize * chunkSize * chunkSize; i++) {
									world.chunkData[id].terrain[i] = 0;
								}
								int kx = int(fabs(pp.x)) % chunkSize;
								int ky = int(fabs(pp.y)) % chunkSize;
								int kz = int(fabs(pp.z)) % chunkSize;
								int blockid = kx + ky * chunkSize + kz * chunkSize * chunkSize;
								world.chunkData[id].terrain[blockid] = selectedColorIndex;
								int size = chunkSize / world.chunks[id].lod;
								world.chunks[id].Compress(&world.chunkData[id]);

								world.chunkData[id].probeMap.Clear({ size,size,size });
								world.chunkData[id].probeMap.Upload(0);
								world.chunkData[id].probeMap.GetBindlessHandle();
								world.handle.handle[id].lightStorageHandle = world.chunkData[id].probeMap.handle;
								if (world.chunkData[id].shortenedData) {
									world.chunkData[id].fluidByteMap.Clear({ size,size,size });
									world.chunkData[id].fluidByteMap.Upload(world.chunkData[id].compressedTerrain);
									world.chunkData[id].fluidByteMap.GetBindlessHandle();
									world.handle.handle[id].handle = world.chunkData[id].fluidByteMap.handle;
								}
								else {
									world.chunkData[id].fluidShortMap.Clear({ size,size,size });
									uint16_t* tt = world.chunks[id].DecompressChunk(&world.chunkData[id]);
									world.chunkData[id].fluidShortMap.Upload(tt);
									free(tt);
									world.chunkData[id].fluidShortMap.GetBindlessHandle();
									world.handle.handle[id].handle = world.chunkData[id].fluidShortMap.handle;

								}
								allocatedThisRun = true;
								world.handle.handle[id].lod = world.chunkData[id].lod;
								for (int dx = -1; dx <= 1; dx++) {
									for (int dy = -1; dy <= 1; dy++) {
										for (int dz = -1; dz <= 1; dz++) {

											bool inGen = false;

											for (int d = 0; d < chunkCount; d++) {
												if (chunksUpdatedThisFrame[d].x == x + dx && chunksUpdatedThisFrame[d].y == y + dy && chunksUpdatedThisFrame[d].z == z + dz) {
													inGen = true;
												}
											}
											if (!inGen) {
												chunksUpdatedThisFrame[chunkCount] = { x + dx,y + dy,z + dz };
												chunkCount++;
											}
										}
									}
								}
							}
							if (world.chunks[id].lod == 1 && world.chunkData[id].lod == 1) {
								if (world.chunks[id].ReadVoxel(&world.chunkData[id], int(fabs(pp.x)) % chunkSize, int(fabs(pp.y)) % chunkSize, int(fabs(pp.z)) % chunkSize) == 0) {
									world.chunks[id].SetTerrain(&world.chunkData[id], int(fabs(pp.x)) % chunkSize, int(fabs(pp.y)) % chunkSize, int(fabs(pp.z)) % chunkSize, selectedColorIndex);
									doneChanges = true;
								}
								for (int dx = -1; dx <= 1; dx++) {
									for (int dy = -1; dy <= 1; dy++) {
										for (int dz = -1; dz <= 1; dz++) {
											bool inGen = false;
											for (int d = 0; d < chunkCount; d++) {
												if (chunksUpdatedThisFrame[d].x == x + dx && chunksUpdatedThisFrame[d].y == y + dy && chunksUpdatedThisFrame[d].z == z + dz) {
													inGen = true;
												}
											}
											if (!inGen) {
												chunksUpdatedThisFrame[chunkCount] = { x + dx,y + dy,z + dz };
												chunkCount++;
											}
										}
									}
								}
							}

						}
					}
				}
				if (chunkCount > 0) {
					for (int i = 0; i < chunkCount; i++) {
						int dx = chunksUpdatedThisFrame[i].x;
						int dy = chunksUpdatedThisFrame[i].y;
						int dz = chunksUpdatedThisFrame[i].z;
						int id = dy * (wx * wz) + dz * wx + dx;
						if (world.chunks[id].lod != 0) {
							world.uploadChunkSSBO(id, &shaders);

						}
					}
					chunkCount = 0;
				}
			}
			Math::IVector2 generateArrayId[1024];
			int generateCount = 0;
			bool leftToGenerate = false;
			for (int x = 0; x < wx; x++) {
				for (int z = 0; z < wz; z++) {

					if (!world.array[x][z]) {
						leftToGenerate = true;
					}
				}
			}
			if (leftToGenerate) {
				for (int i = 0; i < maxMeshUpdate; i++) {
					float lastDistance = renderDistance * chunkSize * 2;
					int chunkX = -1;
					int chunkZ = -1;
					for (int x = 0; x < wx; x++) {
						for (int z = 0; z < wz; z++) {

							if (!world.array[x][z] && generateCount < 10) {
								world.array[x][z] = true;
								generateArrayId[generateCount++] = { x,z };
							}
						}
					}

				}
			}
#pragma omp parallel for schedule(dynamic)
			for (int i = 0; i < generateCount; i++) {
				int nx = generateArrayId[i].x;
				int nz = generateArrayId[i].y;
				int lod = 1;
				float dist = Vector2Distance({ (float)nx * chunkSize + chunkSize / 2,(float)nz * chunkSize + chunkSize / 2 }, { float(viewPort.camera.position.x),float(viewPort.camera.position.z) });
				bool grass = false;

				if (dist < 1920) grass = true;
				if (dist > 960) lod = 2;
				if (dist > 960 * 2) lod = 4;
				if (dist > 960 * 4) lod = 8;
				if (dist > 960 * 8) { lod = 16; }
				if (dist > 960 * 12) { lod = 32; }
				world.setLod[nx][nz] = lod;

				GenerationData gen;
				gen.GenerateMountains(nx, nz);
				gen.highestChunkY += 2;

				for (int y = gen.lowestChunkY; y < gen.highestChunkY && y < wy; y++) {
					int id = y * (wx * wz) + nz * wx + nx;
					world.chunks[id].GeneratePerType(world.selectedType, &world.chunkData[id], gen, nx, y, nz, lod, grass);
				};
				for (int y = gen.lowestChunkY; y < gen.highestChunkY && y < wy; y++) {
					int id = y * (wx * wz) + nz * wx + nx;
					if (!world.chunkData[id].skipped) {

						world.chunks[id].GenerateLod(&world.chunkData[id], nx, y, nz);
						if (!world.chunkData[id].shortenedData) {
							world.chunks[id].Compress(&world.chunkData[id]);
						}
					}
					else {
						world.handle.handle[id].lod = 32;
						world.handle.handle[id].filled = 1;
					}
				};
				free(gen.heightMap);
			}
			for (int i = 0; i < generateCount; i++) {

				int nx = generateArrayId[i].x;
				int nz = generateArrayId[i].y;
				for (int y = 0; y < wy; y++) {
					world.RecalculateParticles(nx, y, nz, &shaders);
				}
			}
			for (int i = 0; i < generateCount; i++) {
				int nx = generateArrayId[i].x;
				int nz = generateArrayId[i].y;

				for (int ny = 0; ny < wy; ny++) {


					int neighbourId = ny * (wx * wz) + nz * wx + nx;
					if (nx < 0 || ny < 0 || nz < 0 || nx >= wx || ny >= wy || nz >= wz) continue;
					if (world.chunks[neighbourId].lod == 0) continue;

					if (world.chunks[neighbourId].voxelCount == 0) {

						world.handle.handle[neighbourId].lod = 0;
						world.uploadChunkSSBO(neighbourId, &shaders);
					}
					int size = chunkSize / world.chunks[neighbourId].lod;
					if (world.chunkData[neighbourId].skipped) {
						world.handle.handle[neighbourId].lod = 32;
						world.handle.handle[neighbourId].filled = 1;
						world.uploadChunkSSBO(neighbourId, &shaders);
					}
					if (world.chunkData[neighbourId].voxelCount != 0 && !world.chunkData[neighbourId].skipped)
					{
						world.chunkData[neighbourId].probeMap.Clear({ size,size,size });
						world.chunkData[neighbourId].probeMap.Upload(0);
						world.chunkData[neighbourId].probeMap.GetBindlessHandle();
						world.handle.handle[neighbourId].lightStorageHandle = world.chunkData[neighbourId].probeMap.handle;

						if (world.chunkData[neighbourId].shortenedData) {
							world.chunkData[neighbourId].fluidByteMap.Clear({ size,size,size });
							world.chunkData[neighbourId].fluidByteMap.Upload(world.chunkData[neighbourId].compressedTerrain);
							world.chunkData[neighbourId].fluidByteMap.GetBindlessHandle();
							world.handle.handle[neighbourId].handle = world.chunkData[neighbourId].fluidByteMap.handle;

						}
						else {
							world.chunkData[neighbourId].fluidShortMap.Clear({ size,size,size });
							uint16_t* tt = world.chunks[neighbourId].DecompressChunk(&world.chunkData[neighbourId]);
							world.chunkData[neighbourId].fluidShortMap.Upload(tt);
							free(tt);
							world.chunkData[neighbourId].fluidShortMap.GetBindlessHandle();
							world.handle.handle[neighbourId].handle = world.chunkData[neighbourId].fluidShortMap.handle;
						}
						world.handle.handle[neighbourId].lod = world.chunkData[neighbourId].lod;
						world.uploadChunkSSBO(neighbourId, &shaders);
					}
				}
			}
			bool leftTomesh = false;
			bool keepRunning = true;
			for (int x = 0; x < wx && keepRunning; x++) {
				for (int z = 0; z < wz && keepRunning; z++) {
					for (int ny = 0; ny < wy && keepRunning; ny++) {
						bool neighborsLoaded =
							x > 0 && x < wx - 1 && z > 0 && z < wz - 1 &&
							world.array[x - 1][z] && world.array[x + 1][z] && world.array[x][z - 1] && world.array[x][z + 1];
						int id = ny * (wx * wz) + z * wx + x;

						if (neighborsLoaded && IsBoxInFrustum({ float(x) * 32,0,float(z) * 32 }, { 32,float(wy) * 32,32 }, viewPort.planes)) {
							if (!world.chunkData[id].updated && world.chunkData[id].voxelCount != 0) {
								if (world.chunkData[id].voxelCount != 0 && !world.chunkData[id].skipped && !world.chunks[id].hardwareRasterize) {
									leftTomesh = true;
									keepRunning = false;
								}
							}
						}
					}
				}
			}
			if (leftTomesh) {

				for (int i = 0; i < maxMeshUpdate; i++) {
					bool keepRunning = true;
					for (int x = 0; x < wx && keepRunning; x++) {
						for (int z = 0; z < wz && keepRunning; z++) {
							if (world.array[x][z]) {
								bool neighborsLoaded =
									x > 0 && x < wx - 1 && z > 0 && z < wz - 1 &&
									world.array[x - 1][z] && world.array[x + 1][z] && world.array[x][z - 1] && world.array[x][z + 1];

								if (neighborsLoaded && IsBoxInFrustum({ float(x) * 32,0,float(z) * 32 }, { 32,float(wy) * 32,32 }, viewPort.planes)) {

									for (int ny = 0; ny < wy && keepRunning; ny++) {
										int id = ny * (wx * wz) + z * wx + x;
										if (!world.chunkData[id].updated && world.chunkData[id].voxelCount != 0) {
											if (world.chunkData[id].voxelCount != 0 && !world.chunkData[id].skipped && !world.chunks[id].hardwareRasterize) {
												world.chunkData[id].updated = true;
												float dist = Vector2Distance({ (float)x * chunkSize + chunkSize / 2,(float)z * chunkSize + chunkSize / 2 }, { float(viewPort.camera.position.x),float(viewPort.camera.position.z) });
												bool grass = false;


												int lod = 1;
												world.softwareRaster[world.drd].x = world.chunks[id].gx;
												world.softwareRaster[world.drd].y = world.chunks[id].gy;
												world.softwareRaster[world.drd].z = world.chunks[id].gz;
												world.drd++;
												keepRunning = false;
											}
										}
									}
								}
							}

						}
					}
				}
			}
			if (world.drd > 0 && !viewPort.raytracePrimaryRays) {
				world.CallGPUMesh(viewPort.raytracePrimaryRays, &shaders);
			}
			offfr++;

			viewPort.Display(frame, resolution.width, resolution.height);
			Anubis::Quad quad;
			quad.Create();
			window.DrawQuad(quad);
			particleRenderer.Update(&world);
			particleRenderer.Render(&shaders, matView, matProj, forward, pos, resolution, frame);
			ImGui_ImplOpenGL3_NewFrame();
			ImGui_ImplGlfw_NewFrame();
			ImGui::NewFrame();
			DebugMenu(grassTimeMs, frustumTimeMs, rasterTimeMs, secondaryRaysMs, simulationTime, trianglesRendered);
			window.UpdateBuffer();

			double elapsed = glfwGetTime() - frameStart;
			double remaining = (1.0 / 150.0) - elapsed;
			if (remaining > 0.0) {
				std::this_thread::sleep_for(std::chrono::duration<double>(remaining));
			}
			frame++;
		}
	}
};
int main() {

	App* app = new App;
	app->MainMenu();


}