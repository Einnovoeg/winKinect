#include "portable_runtime.h"

#include <windows.h>
#include <shellapi.h>

#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr int kResourceKinect20Dll = 201;
constexpr int kResourceKinectV1RuntimeSetup = 202;
constexpr int kResourceKinectV2RuntimeSetup = 203;
constexpr int kResourceKinectV2LanguagePack = 204;

struct RuntimeResource {
    int id;
    const char* filename;
};

const RuntimeResource kCoreRuntimeResources[] = {
    {kResourceKinect20Dll, "Kinect20.dll"},
};

const RuntimeResource kV1InstallerResources[] = {
    {kResourceKinectV1RuntimeSetup, "KinectRuntime-v1.8-Setup.exe"},
};

const RuntimeResource kV2InstallerResources[] = {
    {kResourceKinectV2RuntimeSetup, "KinectRuntime-v2.0_1409-Setup.exe"},
    {kResourceKinectV2LanguagePack, "MSKinectLangPack_enUS.msi"},
};

std::string g_runtime_dir;
std::string g_status;

std::filesystem::path RuntimeRoot() {
    char buffer[MAX_PATH] = {};
    if (GetEnvironmentVariableA("LOCALAPPDATA", buffer, MAX_PATH) > 0) {
        return std::filesystem::path(buffer) / "winKinect" / "runtime";
    }
    if (GetTempPathA(MAX_PATH, buffer) > 0) {
        return std::filesystem::path(buffer) / "winKinect" / "runtime";
    }
    return std::filesystem::temp_directory_path() / "winKinect" / "runtime";
}

bool ResourceSize(int id, DWORD* size) {
    HRSRC resource = FindResourceA(nullptr, MAKEINTRESOURCEA(id), RT_RCDATA);
    if (!resource) {
        return false;
    }
    const DWORD resource_size = SizeofResource(nullptr, resource);
    if (resource_size == 0) {
        return false;
    }
    *size = resource_size;
    return true;
}

bool FileMatchesSize(const std::filesystem::path& path, DWORD expected_size) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return false;
    }
    return std::filesystem::file_size(path, ec) == expected_size && !ec;
}

bool ExtractResource(const RuntimeResource& entry, const std::filesystem::path& directory, std::string* detail) {
    DWORD expected_size = 0;
    if (!ResourceSize(entry.id, &expected_size)) {
        if (detail) {
            *detail = std::string("Resource missing from executable: ") + entry.filename;
        }
        return false;
    }

    const std::filesystem::path output_path = directory / entry.filename;
    if (FileMatchesSize(output_path, expected_size)) {
        return true;
    }

    HRSRC resource = FindResourceA(nullptr, MAKEINTRESOURCEA(entry.id), RT_RCDATA);
    HGLOBAL loaded = LoadResource(nullptr, resource);
    const void* data = loaded ? LockResource(loaded) : nullptr;
    if (!data) {
        if (detail) {
            *detail = std::string("Could not load embedded resource: ") + entry.filename;
        }
        return false;
    }

    std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (detail) {
            *detail = "Could not write portable runtime file: " + output_path.string();
        }
        return false;
    }

    out.write(static_cast<const char*>(data), expected_size);
    if (!out.good()) {
        if (detail) {
            *detail = "Failed while writing portable runtime file: " + output_path.string();
        }
        return false;
    }
    return true;
}

bool ExtractResourceSet(const RuntimeResource* resources, std::size_t count, std::string* detail) {
    const std::filesystem::path root = RuntimeRoot();
    std::error_code ec;
    std::filesystem::create_directories(root, ec);
    if (ec) {
        if (detail) {
            *detail = "Could not create portable runtime cache: " + root.string();
        }
        return false;
    }

    for (std::size_t i = 0; i < count; ++i) {
        if (!ExtractResource(resources[i], root, detail)) {
            return false;
        }
    }
    return true;
}

bool SetRuntimeDllSearchPath(const std::string& directory) {
    using SetDefaultDllDirectoriesFn = BOOL (WINAPI*)(DWORD);
    using AddDllDirectoryFn = DLL_DIRECTORY_COOKIE (WINAPI*)(PCWSTR);

    HMODULE kernel32 = GetModuleHandleA("kernel32.dll");
    auto* set_default_dll_directories = kernel32
        ? reinterpret_cast<SetDefaultDllDirectoriesFn>(GetProcAddress(kernel32, "SetDefaultDllDirectories"))
        : nullptr;
    auto* add_dll_directory = kernel32
        ? reinterpret_cast<AddDllDirectoryFn>(GetProcAddress(kernel32, "AddDllDirectory"))
        : nullptr;

    if (set_default_dll_directories && add_dll_directory) {
        set_default_dll_directories(
            LOAD_LIBRARY_SEARCH_SYSTEM32 |
            LOAD_LIBRARY_SEARCH_APPLICATION_DIR |
            LOAD_LIBRARY_SEARCH_USER_DIRS);

        const int wide_size = MultiByteToWideChar(CP_UTF8, 0, directory.c_str(), -1, nullptr, 0);
        std::wstring wide_directory(static_cast<std::size_t>(wide_size), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, directory.c_str(), -1, wide_directory.data(), wide_size);
        add_dll_directory(wide_directory.c_str());
        return true;
    }

    return SetDllDirectoryA(directory.c_str()) != FALSE;
}

std::string NormalizeGeneration(std::string generation) {
    for (char& ch : generation) {
        ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    }
    if (generation == "1") {
        return "v1";
    }
    if (generation == "2") {
        return "v2";
    }
    return generation;
}

} // namespace

bool InitializePortableRuntime() {
    std::string detail;
    g_runtime_dir = RuntimeRoot().string();

    if (!ExtractResourceSet(kCoreRuntimeResources, std::size(kCoreRuntimeResources), &detail)) {
        g_status = "Portable runtime cache initialized without optional Kinect v2 DLL fallback: " + detail;
    } else {
        g_status = "Portable runtime cache ready: " + g_runtime_dir;
    }

    SetRuntimeDllSearchPath(g_runtime_dir);
    return true;
}

const std::string& PortableRuntimeDirectory() {
    return g_runtime_dir;
}

bool EnsurePortableRuntimeInstaller(const std::string& generation, std::string* installer_path, std::string* detail) {
    const std::string normalized = NormalizeGeneration(generation);
    if (g_runtime_dir.empty()) {
        InitializePortableRuntime();
    }

    if (normalized == "v1") {
        if (!ExtractResourceSet(kV1InstallerResources, std::size(kV1InstallerResources), detail)) {
            return false;
        }
        if (installer_path) {
            *installer_path = (RuntimeRoot() / "KinectRuntime-v1.8-Setup.exe").string();
        }
        return true;
    }

    if (normalized == "v2") {
        if (!ExtractResourceSet(kV2InstallerResources, std::size(kV2InstallerResources), detail)) {
            return false;
        }
        if (installer_path) {
            *installer_path = (RuntimeRoot() / "KinectRuntime-v2.0_1409-Setup.exe").string();
        }
        return true;
    }

    if (detail) {
        *detail = "Unknown Kinect runtime generation: " + generation;
    }
    return false;
}

bool LaunchPortableRuntimeInstaller(const std::string& generation, std::string* detail) {
    std::string installer;
    if (!EnsurePortableRuntimeInstaller(generation, &installer, detail)) {
        return false;
    }

    const std::filesystem::path installer_path(installer);
    HINSTANCE result = ShellExecuteA(
        nullptr,
        "runas",
        installer_path.string().c_str(),
        nullptr,
        installer_path.parent_path().string().c_str(),
        SW_SHOWNORMAL);

    if (reinterpret_cast<intptr_t>(result) <= 32) {
        if (detail) {
            *detail = "Windows rejected runtime installer launch.";
        }
        return false;
    }

    if (detail) {
        *detail = "Launched " + installer;
    }
    return true;
}

std::string PortableRuntimeStatus() {
    return g_status.empty() ? "Portable runtime cache has not been initialized." : g_status;
}
