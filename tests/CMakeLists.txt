cmake_minimum_required(VERSION 3.16)

# Test for rcf-libconfig
add_executable(test_config test_config.cpp)
target_link_libraries(test_config rcf-libconfig)
add_test(NAME ConfigTest COMMAND test_config)

# Test for rcf-camera
add_executable(test_camera test_camera.cpp)
target_link_libraries(test_camera rcf-camera rcf-libconfig)
add_test(NAME CameraTest COMMAND test_camera)

# Test for rcf-media-server (H.264 encoder)
add_executable(test_encoder test_encoder.cpp)
target_link_libraries(test_encoder rcf-media rcf-camera rcf-libconfig)
add_test(NAME EncoderTest COMMAND test_encoder)
