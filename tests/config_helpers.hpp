#pragma once

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <string>

class EnvVar {
  public:
    EnvVar(const char* name, const char* value) : name_{name} {
        if (const char* old = std::getenv(name))
            old_ = old;
        if (value != nullptr)
            setenv(name, value, 1);
        else
            unsetenv(name);
    }

    ~EnvVar() {
        if (old_.empty())
            unsetenv(name_.c_str());
        else
            setenv(name_.c_str(), old_.c_str(), 1);
    }

  private:
    std::string name_;
    std::string old_;
};

inline std::filesystem::path make_config_dir() {
    auto dir = std::filesystem::temp_directory_path() /
               ("parallel-translation-test-" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(dir / "parallel-translation");
    return dir;
}
