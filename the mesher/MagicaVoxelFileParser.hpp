#pragma once
#include <vector>
#include <iostream>
#include "Anubis/AnubisMath.hpp"
#include "pugixml.hpp"
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <sstream>
#include <array>
class VoxFileManager {
	struct LightSource {
		int x;
		int y;
		int z;
		float r;
		float g;
		float b;
		float width; //but based of what radius? Teardown what the hell
		float height;
		float depth;
	};
	struct Voxel {
		int x;
		int y;
		int z;
		uint16_t type;
	};
	struct VoxItem {
		std::string file, object, name;
		Math::Vector3 pos, rot, size;
	};
	//This format is actually terrible, it's so terrible in fact I am writing a manager class for it and not connecting it to my structure class
	//I'll keep it as simple as possible, and as ripe-able out as possible for other people. 
	//If you don't need to write a parser, don't.
	//I'll try to write a palette globalizer, as I know many people want that and the models store their own. Currently it's only voxel positions.
	//It also aims to support loading teardown maps 
	//it's also meant to be per level instanced, yes a bit silly since it will mean having multiple copies of data(but it's not that much data, and it can be streamed in and out)
public:
	std::map<std::string, std::vector<Voxel>> voxelData;
	std::map<std::string, std::vector<Color>> paletteData;
	std::map<std::string, VoxItem> voxItemData;

	static const char* GetAttribute(pugi::xml_node n, const char* name) {
		if (n.attribute(name)) {
			return n.attribute(name).value();
		}
		return "";
	}
	static Math::Vector3 ReadVector3(pugi::xml_node n, const char* attr) {
		Math::Vector3 vector = { -1,-1,-1 };
		pugi::xml_attribute attribute = n.attribute(attr);
		if (!attribute) return vector;
		std::istringstream ss(attribute.value());
		ss >> vector.x >> vector.y >> vector.z;
		return vector;
	}
	static std::vector<VoxItem> CollectVox(pugi::xml_node n) {
		std::vector<pugi::xml_node> stack;
		stack.push_back(n);
		std::vector<VoxItem> out;
		while (!stack.empty()) {
			pugi::xml_node node = stack.back();
			stack.pop_back();

			for (pugi::xml_node c = node.first_child(); c; c = c.next_sibling()) {
				if (c.type() != pugi::node_element) continue;

				if (strcmp(c.name(), "vox") == 0) {
					VoxItem v;
					v.file = GetAttribute(c, "file");
					v.object = GetAttribute(c, "object");
					v.name = GetAttribute(c, "name");
					v.pos = ReadVector3(c, "pos");
					v.rot = ReadVector3(c, "rot");
					v.size = ReadVector3(c, "size");
					out.push_back(v);
				}

				stack.push_back(c);
			}
		}
		return out;
	}
	static  std::vector<pugi::xml_node> CollectLights(const pugi::xml_node& n) {
		pugi::xml_node element = n.first_child();
		std::vector<pugi::xml_node> out;
		while (element) {
			if (element.type() == pugi::node_element) {
				if (std::string(element.name()) == "light") {
					out.push_back(element);
				}
				if (element.first_child()) {
					element = element.first_child();
					continue;
				}
			}

			while (element && element != n && !element.next_sibling()) {
				element = element.parent();
			}
			if (element == n) { 
				break; 
			}
			element = element.next_sibling();
		}
		return out;
	}
	bool LoadVox(std::string path, std::vector<Voxel>& voxels, std::vector<Color>& palette)
	{
		std::ifstream file(path, std::ios::binary);
		if (!file) return false;

		char magic[4];
		if (!file.read(magic, 4) || std::memcmp(magic, "VOX ", 4) != 0) return false;

		uint32_t version = 0;
		file.read((char*)(&version), 4);

		char mainId[4];
		uint32_t mainContent = 0, mainChildren = 0;
		file.read(mainId, 4);
		file.read((char*)(&mainContent), 4);
		file.read((char*)(&mainChildren), 4);
		if (!file) return false;

		std::streampos end = file.tellg() + (std::streamoff)(mainContent)+(std::streamoff)(mainChildren);

		int paletteCount = 256;
		Color colors[256];
		bool hasRgba = false;

		while (file.tellg() < end)
		{
			char id[4];
			uint32_t content = 0, children = 0;

			file.read(id, 4);
			if (!file) break;
			file.read((char*)(&content), 4);
			file.read((char*)(&children), 4);
			if (!file) break;

			std::streampos contentPos = file.tellg();
			std::streampos next = contentPos + (std::streamoff)(content)+(std::streamoff)(children);

			std::string chunkId(id, 4);

			if (chunkId == "PACK")
			{
				uint32_t numColors = 0;
				if (file.read((char*)(&numColors), 4))
					paletteCount = (int)(numColors);
			}
			else if (chunkId == "XYZI")
			{
				uint32_t count = 0;
				file.read((char*)(&count), 4);
				if (!file) return false;

				for (uint32_t i = 0; i < count; ++i)
				{
					uint8_t x, y, z, c;
					if (!file.read((char*)(&x), 1) ||
						!file.read((char*)(&y), 1) ||
						!file.read((char*)(&z), 1) ||
						!file.read((char*)(&c), 1))
						return false;

					if (c == 0) continue;
					voxels.push_back({ x, y, z, c });
				}
			}
			else if (chunkId == "RGBA")
			{
				for (int i = 0; i < paletteCount; ++i)
				{
					uint8_t r, g, b, a;
					if (!file.read((char*)(&r), 1)) break;
					if (!file.read((char*)(&g), 1)) break;
					if (!file.read((char*)(&b), 1)) break;
					if (!file.read((char*)(&a), 1)) break;
					colors[i] = { r, g, b, a };
				}
				hasRgba = true;
			}

			file.seekg(next);
		}

		if (!hasRgba) return false;

		for (int i = 0; i < paletteCount; ++i) palette.push_back(colors[i]);

		return !voxels.empty();
	}
	std::vector<std::string> SplitPath(std::string path) {
		std::vector<std::string> parts;
		size_t start = 0;
		while (start <= path.size()) {
			size_t slash = path.find('/', start);
			if (slash == std::string::npos) {
				if (start < path.size())
					parts.emplace_back(path, start);
				break;
			}
			if (slash > start) 
				parts.emplace_back(path, start, slash - start);
			start = slash + 1;
		}
		return parts;
	}
	void LoadLevel(std::string startpath) {

		std::string XMLlocation = startpath + "/main.xml";

		pugi::xml_document doc;
		pugi::xml_parse_result result = doc.load_file(XMLlocation.c_str());
		if (!result) return;

		pugi::xml_node scene = doc.child("scene");
		Math::Vector3  rot = ReadVector3(scene, "rot");
		std::vector<VoxItem> voxes = CollectVox(scene);
		std::map<std::string, std::vector<VoxItem>> objectTypeCount;
		for (auto& v : voxes) {
			
			std::vector<std::string> path = SplitPath(v.file);
			bool building = false;
			for (auto t : path) {
				if (t == "building") building = true;
			}
			if (building) {
				std::string filePath = "";
				if (path[1] != "assets") filePath += "assets/";
				for (int i = 1; i < path.size(); i++) {
					filePath += path[i];
					if (i != path.size() - 1) filePath += "/";
				}
				objectTypeCount[filePath].push_back(v);
			}
		}
		for (const auto& kv : objectTypeCount) {
			std::string completePath = startpath +"/" + kv.first;
			
			if (!LoadVox(completePath, voxelData[kv.first], paletteData[kv.first])) {
				std::cerr << "Failed to parse: " << completePath << "\n";
			}
			else {
				std::cout << completePath << " -> " << voxelData[kv.first].size() << " voxels\n";
			}
			MergePaletteIntoGlobal(voxelData[kv.first], paletteData[kv.first]);
			for (const auto object : objectTypeCount[kv.first]) {

				//std::cout << object.file << " " << object.name << " " << object.pos.x << " " << object.pos.y << " " << object.pos.z << " " << object.rot.x << " " << object.rot.y << " " << object.rot.z << "\n";
			}
		}
		
		std::vector<pugi::xml_node> lights;
		for (auto t : CollectLights(scene)) {
			lights.push_back(t);
		}
		std::cout << "Found " << lights.size() << " light sources\n";
		for (auto& l : lights) {
			LightSource light;
			light.r = 0;
			light.g = 0;
			light.b = 0;
			const char* value = GetAttribute(l, "color");

			float r = 0.0f, g = 0.0f, b = 0.0f;
			if (std::sscanf(value, "%f %f %f", &r, &g, &b) == 3) {
				light.r = r;
				light.g = g;
				light.b = b;
			}
			float width = 0.0f, height = 0.0f, depth = 0.0f;
			if (std::sscanf(value, "%f, %f, %f", &width, &height, &depth)) {
				light.width = width;
				light.height = height;
				light.depth = depth;
			}
		}
	}
	static std::vector<uint16_t> MergePaletteIntoGlobal(std::vector<Voxel>& voxels, const std::vector<Color>& filePalette)
	{
		std::vector<uint16_t> lut;
		lut.reserve(256);
		if (filePalette.empty()) return lut;

		std::unordered_map<uint32_t, uint16_t> lookup;
		lookup.reserve(palette.size() * 2);
		for (int i = 0; i < (int)palette.size(); ++i)
		{
			const Color& c = palette[i];
			lookup.emplace(
				((uint32_t)c.r << 24) | ((uint32_t)c.g << 16) |
				((uint32_t)c.b << 8) | (uint32_t)c.a,
				(uint16_t)i);
		}

		const int fileCount = (int)filePalette.size();
		for (int i = 0; i < fileCount; ++i)
		{
			const Color& fc = filePalette[i];
			uint32_t key = ((uint32_t)fc.r << 24) | ((uint32_t)fc.g << 16) | ((uint32_t)fc.b << 8);

			auto it = lookup.find(key);
			if (it != lookup.end())
			{
				lut[i] = it->second;
			}
			else
			{
				uint16_t newIndex = (uint16_t)palette.size();
				palette.push_back(fc);
				lookup.emplace(key, newIndex);
				lut[i] = newIndex;
			}
		}

		for (auto& v : voxels)
		{
			uint8_t idx = (uint8_t)(v.type - 1);
			if (idx >= fileCount) continue;
			v.type = lut[idx];
		}
		return lut;
	}
};
