#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include <string>
#include <mutex>
#include <memory>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

/**
 * @brief Configuration Manager for RCF Camera System
 *
 * Thread-safe configuration management with support for:
 * - JSON file loading/saving
 * - Type-safe value access
 * - Default values
 * - Hot reload capability
 */
class ConfigManager {
public:
    /**
     * @brief Constructor
     * @param config_file Path to JSON configuration file
     */
    explicit ConfigManager(const std::string& config_file = "");

    /**
     * @brief Load configuration from file
     * @param config_file Path to JSON file
     * @return true if successful, false otherwise
     */
    bool load(const std::string& config_file);

    /**
     * @brief Save configuration to file
     * @param config_file Path to save to (uses loaded file if empty)
     * @return true if successful, false otherwise
     */
    bool save(const std::string& config_file = "");

    /**
     * @brief Get integer value
     * @param key JSON path (e.g., "camera.width")
     * @param default_value Default if key doesn't exist
     * @return Value or default
     */
    int getInt(const std::string& key, int default_value = 0);

    /**
     * @brief Get string value
     * @param key JSON path
     * @param default_value Default if key doesn't exist
     * @return Value or default
     */
    std::string getString(const std::string& key, const std::string& default_value = "");

    /**
     * @brief Get boolean value
     * @param key JSON path
     * @param default_value Default if key doesn't exist
     * @return Value or default
     */
    bool getBool(const std::string& key, bool default_value = false);

    /**
     * @brief Get double value
     * @param key JSON path
     * @param default_value Default if key doesn't exist
     * @return Value or default
     */
    double getDouble(const std::string& key, double default_value = 0.0);

    /**
     * @brief Set integer value
     * @param key JSON path
     * @param value New value
     */
    void setInt(const std::string& key, int value);

    /**
     * @brief Set string value
     * @param key JSON path
     * @param value New value
     */
    void setString(const std::string& key, const std::string& value);

    /**
     * @brief Set boolean value
     * @param key JSON path
     * @param value New value
     */
    void setBool(const std::string& key, bool value);

    /**
     * @brief Set double value
     * @param key JSON path
     * @param value New value
     */
    void setDouble(const std::string& key, double value);

    /**
     * @brief Check if key exists
     * @param key JSON path
     * @return true if exists
     */
    bool hasKey(const std::string& key);

    /**
     * @brief Get entire configuration as JSON
     * @return JSON object
     */
    json getConfig();

    /**
     * @brief Check if configuration is loaded
     * @return true if loaded
     */
    bool isLoaded() const { return m_loaded; }

    /**
     * @brief Get configuration file path
     * @return File path
     */
    std::string getFilePath() const { return m_config_file; }

    /**
     * @brief Create default configuration
     * @return Default JSON configuration
     */
    static json createDefaultConfig();

private:
    /**
     * @brief Navigate to nested JSON value using dot notation
     * @param key JSON path (e.g., "camera.width")
     * @param create Create missing keys if true
     * @return Pointer to JSON value or nullptr
     */
    json* navigateToKey(const std::string& key, bool create = false);

    std::string m_config_file;     ///< Configuration file path
    json m_config;                  ///< Configuration data
    std::mutex m_mutex;             ///< Thread safety
    bool m_loaded;                  ///< Load status
};

#endif // CONFIG_MANAGER_H
