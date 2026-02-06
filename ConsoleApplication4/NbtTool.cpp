#include "NbtReader.h"
#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <sstream>

// Helper to print tag for debugging
void printTag(const NBT::Tag& tag, int indent = 0) {
    std::string spaces(indent, ' ');
    std::cout << spaces << "Tag: " << tag.name << " (Type: " << tag.type << ")" << std::endl;
}

struct BlockInfo {
    int x, y, z;
    std::string name;
    std::string properties;
};

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cout << "Usage: NbtTool <file.nbt> [output.csv]" << std::endl;
        return 1;
    }

    std::string inputFile = argv[1];
    std::string outputFile = (argc >= 3) ? argv[2] : "blocks.csv";

    NBT::Reader reader;
    try {
        std::cout << "Reading " << inputFile << "..." << std::endl;
        NBT::Tag root = reader.parse(inputFile);
        std::cout << "Successfully parsed NBT." << std::endl;

        // Verify it is a structure file
        NBT::Tag* blocksTag = root.get("blocks");
        NBT::Tag* paletteTag = root.get("palette");

        if (!blocksTag || !paletteTag) {
            std::cerr << "Error: Missing 'blocks' or 'palette' tag. Is this a valid Structure Block file?" << std::endl;
            return 1;
        }

        // Parse Palette
        std::cout << "Parsing palette..." << std::endl;
        std::vector<std::pair<std::string, std::string>> palette;
        auto& paletteList = std::get<std::vector<NBT::Tag>>(paletteTag->payload);

        for (auto& entry : paletteList) {
            NBT::Tag* nameTag = entry.get("Name");
            std::string blockName = nameTag ? std::get<std::string>(nameTag->payload) : "minecraft:air";

            std::string propsStr = "";
            NBT::Tag* propsTag = entry.get("Properties");
            if (propsTag) {
                auto& propsMap = std::get<std::map<std::string, NBT::Tag>>(propsTag->payload);
                for (auto const& [key, val] : propsMap) {
                    if (!propsStr.empty()) propsStr += ";";
                    propsStr += key + "=" + std::get<std::string>(val.payload);
                }
            }
            palette.push_back({ blockName, propsStr });
        }
        std::cout << "Palette size: " << palette.size() << std::endl;

        // Parse Blocks
        std::cout << "Parsing blocks..." << std::endl;
        std::vector<BlockInfo> blocks;
        auto& blocksList = std::get<std::vector<NBT::Tag>>(blocksTag->payload);

        for (auto& block : blocksList) {
            NBT::Tag* posTag = block.get("pos");
            NBT::Tag* stateTag = block.get("state");

            if (posTag && stateTag) {
                auto& posList = std::get<std::vector<NBT::Tag>>(posTag->payload);
                int x = std::get<int32_t>(posList[0].payload);
                int y = std::get<int32_t>(posList[1].payload);
                int z = std::get<int32_t>(posList[2].payload);

                int stateId = std::get<int32_t>(stateTag->payload);

                if (stateId >= 0 && stateId < palette.size()) {
                    blocks.push_back({ x, y, z, palette[stateId].first, palette[stateId].second });
                }
            }
        }
        std::cout << "Found " << blocks.size() << " blocks." << std::endl;

        // Save to CSV
        std::ofstream out(outputFile);
        out << "x,y,z,block,properties\n";
        for (const auto& b : blocks) {
            out << b.x << "," << b.y << "," << b.z << "," << b.name << "," << b.properties << "\n";
        }
        out.close();
        std::cout << "Saved block data to " << outputFile << std::endl;

    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
