#ifndef PORTABLE_RUNTIME_H
#define PORTABLE_RUNTIME_H

#include <string>

bool InitializePortableRuntime();
const std::string& PortableRuntimeDirectory();
bool EnsurePortableRuntimeInstaller(const std::string& generation, std::string* installer_path, std::string* detail);
bool LaunchPortableRuntimeInstaller(const std::string& generation, std::string* detail);
std::string PortableRuntimeStatus();

#endif // PORTABLE_RUNTIME_H
