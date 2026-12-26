#include "pch.h"
#include "Utilities/DiscList.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

static std::filesystem::path ToPath(const std::string& path)
{
	return std::filesystem::u8path(path);
}

static std::string ToString(const std::filesystem::path& path)
{
	auto text = path.u8string();
	return std::string(text.begin(), text.end());
}

static std::string ToLower(std::string text)
{
	std::transform(text.begin(), text.end(), text.begin(), [](char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; });
	return text;
}

static std::vector<std::string> ReadListFile(const std::string& path)
{
	std::vector<std::string> discs;
	std::ifstream file(ToPath(path), std::ios::binary);
	std::string line;
	bool firstLine = true;
	while(std::getline(file, line)) {
		if(firstLine && line.compare(0, 3, "\xEF\xBB\xBF") == 0) {
			line = line.substr(3);
		}
		firstLine = false;

		while(!line.empty() && (unsigned char)line.back() <= ' ') {
			line.pop_back();
		}
		if(!line.empty() && line[0] != '#') {
			std::filesystem::path disc = ToPath(line);
			discs.push_back(ToString(disc.is_absolute() ? disc : ToPath(path).parent_path() / disc));
		}
	}
	return discs;
}

//Position of the disc's number in a file name, or npos
static size_t FindDiscNumber(const std::string& name)
{
	std::string text = ToLower(name);
	for(const char* word : { "disc", "disk", "cd" }) {
		size_t pos = text.rfind(word);
		while(pos != std::string::npos) {
			size_t number = pos + strlen(word);
			while(number < text.size() && (text[number] == ' ' || text[number] == '_' || text[number] == '-')) {
				number++;
			}
			if(number < text.size() && isdigit((unsigned char)text[number])) {
				return number;
			}
			pos = pos > 0 ? text.rfind(word, pos - 1) : std::string::npos;
		}
	}
	return std::string::npos;
}

bool DiscList::IsListFile(const std::string& path)
{
	return ToLower(ToString(ToPath(path).extension())) == ".m3u";
}

std::vector<std::string> DiscList::GetDiscs(const std::string& path)
{
	if(IsListFile(path)) {
		return ReadListFile(path);
	}

	//Same name until the number of the disc, and same type of file
	std::filesystem::path file = ToPath(path);
	std::string name = ToLower(ToString(file.filename()));
	size_t numberPos = FindDiscNumber(name);
	std::vector<std::pair<int, std::string>> discs;
	if(numberPos != std::string::npos) {
		std::error_code error;
		std::string extension = ToLower(ToString(file.extension()));
		for(auto it = std::filesystem::directory_iterator(file.parent_path().empty() ? "." : file.parent_path(), error); !error && it != std::filesystem::directory_iterator(); it.increment(error)) {
			std::string other = ToLower(ToString(it->path().filename()));
			if(FindDiscNumber(other) == numberPos && other.compare(0, numberPos, name, 0, numberPos) == 0 && ToLower(ToString(it->path().extension())) == extension) {
				discs.push_back({ atoi(other.c_str() + numberPos), ToString(file.parent_path() / it->path().filename()) });
			}
		}
		std::sort(discs.begin(), discs.end());
	}

	std::vector<std::string> result;
	for(auto& disc : discs) {
		result.push_back(disc.second);
	}
	if(std::find(result.begin(), result.end(), path) == result.end()) {
		return { path };
	}
	return result;
}
