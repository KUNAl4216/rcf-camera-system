#include "config_manager.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>

ConfigManager::ConfigManager(const std::string& config_file)
    : m_config_file(config_file), m_loaded(false) {
    if (!config_file.empty()) {
        load(config_file);
    }
}

bool ConfigManager::load(const std::string& config_file) {
    std::lock_guard<std::mutex> lock(m_mutex);

    try {
        std::ifstream file(config_file);
        if (!file.is_open()) {
            std::cerr << "Failed to open config file: " << config_file << std::endl;

            // Create default config if file doesn't exist
            m_config = createDefaultConfig();
            m_config_file = config_file;
            m_loaded = true;

            // Save default config
            std::ofstream out(config_file);
            if (out.is_open()) {
                out << m_config.dump(4);  // Pretty print with 4-space indent
                out.close();
                std::cout << "Created default config: " << config_file << std::endl;
            }

            return true;
        }

        file >> m_config;
        file.close();

        m_config_file = config_file;
        m_loaded = true;

        std::cout << "Loaded config from: " << config_file << std::endl;
        return true;

    } catch (const std::exception& e) {
        std::cerr << "Error loading config: " << e.what() << std::endl;
        m_loaded = false;
        return false;
    }
}

bool ConfigManager::save(const std::string& config_file) {
    std::lock_guard<std::mutex> lock(m_mutex);

    std::string file_path = config_file.empty() ? m_config_file : config_file;

    try {
        std::ofstream file(file_path);
        if (!file.is_open()) {
            std::cerr << "Failed to open config file for writing: " << file_path << std::endl;
            return false;
        }

        file << m_config.dump(4);  // Pretty print
        file.close();

        std::cout << "Saved config to: " << file_path << std::endl;
        return true;

    } catch (const std::exception& e) {
        std::cerr << "Error saving config: " << e.what() << std::endl;
        return false;
    }
}

json* ConfigManager::navigateToKey(const std::string& key, bool create) {
    json* current = &m_config;

    // Split key by '.'
    std::istringstream iss(key);
    std::string part;
    std::vector<std::string> parts;

    while (std::getline(iss, part, '.')) {
        parts.push_back(part);
    }

    // Navigate through nested objects
    for (size_t i = 0; i < parts.size(); ++i) {
        const std::string& p = parts[i];

        if (!current->contains(p)) {
            if (create && i < parts.size()) {
                // Create missing intermediate objects
                (*current)[p] = json::object();
            } else {
                return nullptr;
            }
        }

        current = &((*current)[p]);
    }

    return current;
}

int ConfigManager::getInt(const std::string& key, int default_value) {
    std::lock_guard<std::mutex> lock(m_mutex);

    json* value = navigateToKey(key);
    if (value && value->is_number_integer()) {
        return value->get<int>();
    }

    return default_value;
}

std::string ConfigManager::getString(const std::string& key, const std::string& default_value) {
    std::lock_guard<std::mutex> lock(m_mutex);

    json* value = navigateToKey(key);
    if (value && value->is_string()) {
        return value->get<std::string>();
    }

    return default_value;
}

bool ConfigManager::getBool(const std::string& key, bool default_value) {
    std::lock_guard<std::mutex> lock(m_mutex);

    json* value = navigateToKey(key);
    if (value && value->is_boolean()) {
        return value->get<bool>();
    }

    return default_value;
}

double ConfigManager::getDouble(const std::string& key, double default_value) {
    std::lock_guard<std::mutex> lock(m_mutex);

    json* value = navigateToKey(key);
    if (value && value->is_number()) {
        return value->get<double>();
    }

    return default_value;
}

void ConfigManager::setInt(const std::string& key, int value) {
    std::lock_guard<std::mutex> lock(m_mutex);

    json* target = navigateToKey(key, true);
    if (target) {
        *target = value;
    }
}

void ConfigManager::setString(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(m_mutex);

    json* target = navigateToKey(key, true);
    if (target) {
        *target = value;
    }
}

void ConfigManager::setBool(const std::string& key, bool value) {
    std::lock_guard<std::mutex> lock(m_mutex);

    json* target = navigateToKey(key, true);
    if (target) {
        *target = value;
    }
}

void ConfigManager::setDouble(const std::string& key, double value) {
    std::lock_guard<std::mutex> lock(m_mutex);

    json* target = navigateToKey(key, true);
    if (target) {
        *target = value;
    }
}

bool ConfigManager::hasKey(const std::string& key) {
    std::lock_guard<std::mutex> lock(m_mutex);
    return navigateToKey(key) != nullptr;
}

json ConfigManager::getConfig() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_config;
}

json ConfigManager::createDefaultConfig() {
    return json{
        {"camera", {
            {"device", "/dev/video0"},
            {"width", 1920},
            {"height", 1080},
            {"fps", 30},
            {"format", "YUYV"},
            {"auto_exposure", true},
            {"auto_white_balance", true}
        }},
        {"encoder", {
            {"codec", "h264_v4l2m2m"},
            {"bitrate_kbps", 2500},
            {"gop_size", 60},
            {"preset", "ultrafast"},
            {"profile", "baseline"}
        }},
        {"rtsp", {
            {"port", 8554},
            {"stream_name", "camera"},
            {"enable_multicast", false},
            {"multicast_address", "224.1.1.1"},
            {"multicast_port", 5000}
        }},
        {"network", {
            {"ipv4_address", "192.168.1.100"},
            {"subnet_mask", "255.255.255.0"},
            {"gateway", "192.168.1.1"},
            {"dns_primary", "8.8.8.8"},
            {"dns_secondary", "8.8.4.4"}
        }},
        {"system", {
            {"log_level", "INFO"},
            {"enable_processing", true},
            {"storage_path", "/var/camera/recordings"},
            {"max_recording_size_mb", 1024},
            {"enable_motion_detection", false}
        }}
    };
}
