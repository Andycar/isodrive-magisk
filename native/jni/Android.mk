LOCAL_PATH := $(call my-dir)

# Keep the pinned upstream CLI and its traditional mount options intact.
include $(CLEAR_VARS)
LOCAL_MODULE := isodrive_legacy
LOCAL_C_INCLUDES := $(LOCAL_PATH)/isodrive/src/include
LOCAL_CPPFLAGS := -Dmain=isodrive_legacy_main
LOCAL_SRC_FILES := \
    isodrive/src/util.cpp \
    isodrive/src/configfsisomanager.cpp \
    isodrive/src/androidusbisomanager.cpp \
    isodrive/src/main.cpp
include $(BUILD_STATIC_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := isodrive
LOCAL_SRC_FILES := uefi.cpp
LOCAL_STATIC_LIBRARIES := isodrive_legacy
include $(BUILD_EXECUTABLE)
