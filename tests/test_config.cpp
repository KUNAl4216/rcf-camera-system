#include "config_manager.h"
#include <iostream>
#include <cassert>

int main() {
    std::cout << "=== Testing ConfigManager ===" << std::endl;

    // Test 1: Create config with default values
    ConfigManager config("test_config.json");

    if (!config.isLoaded()) {
        std::cerr << "Failed to load config!" << std::endl;
        return 1;
    }

    // Test 2: Read default values
    std::cout << "\n--- Reading default values ---" << std::endl;
    std::string device = config.getString("camera.device");
    int width = config.getInt("camera.width");
    int height = config.getInt("camera.height");
    int fps = config.getInt("camera.fps");
    int bitrate = config.getInt("encoder.bitrate_kbps");
    bool processing = config.getBool("system.enable_processing");

    std::cout << "Camera device: " << device << std::endl;
    std::cout << "Resolution: " << width << "x" << height << std::endl;
    std::cout << "FPS: " << fps << std::endl;
    std::cout << "Bitrate: " << bitrate << " kbps" << std::endl;
    std::cout << "Processing enabled: " << (processing ? "yes" : "no") << std::endl;

    // Test 3: Modify values
    std::cout << "\n--- Modifying values ---" << std::endl;
    config.setInt("camera.width", 1280);
    config.setInt("camera.height", 720);
    config.setInt("encoder.bitrate_kbps", 3000);
    config.setBool("system.enable_processing", false);

    // Test 4: Verify changes
    assert(config.getInt("camera.width") == 1280);
    assert(config.getInt("camera.height") == 720);
    assert(config.getInt("encoder.bitrate_kbps") == 3000);
    assert(config.getBool("system.enable_processing") == false);

    std::cout << "New resolution: " << config.getInt("camera.width") << "x"
              << config.getInt("camera.height") << std::endl;
    std::cout << "New bitrate: " << config.getInt("encoder.bitrate_kbps") << " kbps" << std::endl;

    // Test 5: Save configuration
    std::cout << "\n--- Saving configuration ---" << std::endl;
    if (config.save()) {
        std::cout << "Configuration saved successfully!" << std::endl;
    }

    // Test 6: Reload and verify
    std::cout << "\n--- Reloading configuration ---" << std::endl;
    ConfigManager config2("test_config.json");
    assert(config2.getInt("camera.width") == 1280);
    assert(config2.getInt("camera.height") == 720);
    std::cout << "Reloaded config matches saved values!" << std::endl;

    // Test 7: Test default values
    std::cout << "\n--- Testing default values ---" << std::endl;
    int nonexistent = config.getInt("nonexistent.key", 999);
    assert(nonexistent == 999);
    std::cout << "Default value test passed!" << std::endl;

    // Test 8: Test hasKey
    std::cout << "\n--- Testing key existence ---" << std::endl;
    assert(config.hasKey("camera.device") == true);
    assert(config.hasKey("nonexistent.key") == false);
    std::cout << "Key existence test passed!" << std::endl;

    std::cout << "\n=== All tests passed! ===" << std::endl;
    return 0;
}
