// The file system for the tests: the one of the machine (the FileSystemUtil of the frontend needs the rest of it),
// with the folder of the app in RS_TEST_HOME.
#include "Paths.h"
#include "utils/FileSystemUtil.h"

#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>

#include <cstdio>
#include <cstdlib>
#include <string>

Paths* Paths::_instance = nullptr;

// (the data and what the frontend makes for itself are in the same folder here)
Paths::Paths()
{
	const char* home = getenv("RS_TEST_HOME");
	mDataPath = mFrontendPath = std::string(home == nullptr ? "/tmp" : home) + "/retrostation";
}

namespace Utils
{
	namespace FileSystem
	{
		bool exists(const std::string& path, bool enableCache)
		{
			struct stat info;
			return stat(path.c_str(), &info) == 0;
		}

		bool isRegularFile(const std::string& path)
		{
			struct stat info;
			return stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode);
		}

		bool isDirectory(const std::string& path)
		{
			struct stat info;
			return stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
		}

		bool createDirectory(const std::string& path)
		{
			if (isDirectory(path))
				return true;

			std::string partial;

			for (size_t i = 0; i <= path.size(); i++)
			{
				if (i == path.size() || path[i] == '/')
				{
					if (!partial.empty() && partial != "/")
						::mkdir(partial.c_str(), 0755);
				}

				if (i < path.size())
					partial += path[i];
			}

			return isDirectory(path);
		}

		bool removeFile(const std::string& path)
		{
			return ::remove(path.c_str()) == 0;
		}

		bool renameFile(const std::string& from, const std::string& to, bool overWrite)
		{
			if (!overWrite && exists(to))
				return false;

			return ::rename(from.c_str(), to.c_str()) == 0;
		}

		void forgetFile(const std::string& path) { }

		std::string getParent(const std::string& path)
		{
			const size_t at = path.find_last_of('/');
			return at == std::string::npos ? "" : path.substr(0, at);
		}

		std::string getFileName(const std::string& path)
		{
			const size_t at = path.find_last_of('/');
			return at == std::string::npos ? path : path.substr(at + 1);
		}

		std::string getStem(const std::string& path)
		{
			const std::string name = getFileName(path);
			return name.substr(0, name.find_last_of('.'));
		}

		std::string getExtension(const std::string& path, bool withPoint)
		{
			const std::string name = getFileName(path);
			const size_t at = name.find_last_of('.');

			if (at == std::string::npos)
				return "";

			return withPoint ? name.substr(at) : name.substr(at + 1);
		}

		fileList getDirectoryFiles(const std::string& path)
		{
			fileList files;

			DIR* folder = opendir(path.c_str());
			if (folder == nullptr)
				return files;

			while (struct dirent* entry = readdir(folder))
			{
				const std::string name = entry->d_name;
				if (name == "." || name == "..")
					continue;

				FileInfo info;
				info.path = path + "/" + name;
				info.hidden = !name.empty() && name[0] == '.';
				info.directory = isDirectory(info.path);
				files.push_back(info);
			}

			closedir(folder);
			return files;
		}

		stringList getDirContent(const std::string& path, const bool recursive, const bool includeHidden)
		{
			stringList files;
			for (const FileInfo& file : getDirectoryFiles(path))
			{
				if (!includeHidden && file.hidden)
					continue;

				files.push_back(file.path);
				if (recursive && file.directory)
					for (const std::string& inside : getDirContent(file.path, true, includeHidden))
						files.push_back(inside);
			}

			return files;
		}
	}
}
