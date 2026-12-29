#include "arisa32/asset_input.h"
#include <jni.h>
#include <memory>
#include <string>

namespace {
class ThreadEnv {
    JavaVM* vm_;
    bool attached_ = false;
public:
    JNIEnv* env = nullptr;
    explicit ThreadEnv(JavaVM* vm) : vm_(vm) {
        if (vm_->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_EDETACHED)
            attached_ = vm_->AttachCurrentThread(&env, nullptr) == JNI_OK;
    }
    ~ThreadEnv() { if (attached_) vm_->DetachCurrentThread(); }
};

struct Reader {
    JavaVM* vm;
    jobject client;
    jmethodID method;
    Reader(JavaVM* vm, jobject client, jmethodID method) : vm(vm), client(client), method(method) {}
    ~Reader() {
        ThreadEnv thread(vm);
        if (thread.env) thread.env->DeleteGlobalRef(client);
    }
    bool read(uint32_t file, uint64_t block, uint8_t* dst, size_t size, dc4::BridgeStream stream) const {
        ThreadEnv thread(vm);
        JNIEnv* env = thread.env;
        if (!env || size > dc4::bridge_block_bytes * dc4::bridge_max_blocks) return false;
        auto bytes = static_cast<jbyteArray>(env->CallObjectMethod(client, method,
                static_cast<jint>(file), static_cast<jlong>(block), static_cast<jint>(size),
                static_cast<jlong>(stream.size), static_cast<jboolean>(stream.replay)));
        if (env->ExceptionCheck()) { env->ExceptionClear(); return false; }
        if (!bytes) return false;
        const bool valid = env->GetArrayLength(bytes) == static_cast<jsize>(size);
        if (valid) env->GetByteArrayRegion(bytes, 0, static_cast<jsize>(size), reinterpret_cast<jbyte*>(dst));
        env->DeleteLocalRef(bytes);
        if (env->ExceptionCheck()) { env->ExceptionClear(); return false; }
        return valid;
    }
};
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_dc4engine_BridgeClient_mount(JNIEnv* env, jobject client, jstring path, jbyteArray data, jstring overlay, jint window) {
    if (!path || !data || !overlay) return JNI_FALSE;
    const auto size = env->GetArrayLength(data);
    if (size <= 0 || size > 8 * 1024 * 1024) return JNI_FALSE;
    const char* root = env->GetStringUTFChars(path, nullptr);
    if (!root) return JNI_FALSE;
    std::string dir(root);
    env->ReleaseStringUTFChars(path, root);
    std::string manifest(size, '\0');
    env->GetByteArrayRegion(data, 0, size, reinterpret_cast<jbyte*>(manifest.data()));
    if (env->ExceptionCheck()) return JNI_FALSE;
    JavaVM* vm = nullptr;
    if (env->GetJavaVM(&vm) != JNI_OK) return JNI_FALSE;
    auto type = env->GetObjectClass(client);
    if (!type) return JNI_FALSE;
    auto method = env->GetMethodID(type, "readBlock", "(IJIJZ)[B");
    if (!method) return JNI_FALSE;
    auto ref = env->NewGlobalRef(client);
    if (!ref) return JNI_FALSE;
    auto reader = std::make_shared<Reader>(vm, ref, method);
    const bool mounted = dc4::mount_bridge(dir, manifest, [reader](uint32_t file, uint64_t block, uint8_t* dst, size_t n, dc4::BridgeStream stream) {
        return reader->read(file, block, dst, n, stream);
    }, dc4::bridge_cache_bytes, size_t(window));
    if (!mounted || !env->GetStringUTFLength(overlay)) return mounted;
    const char* patch = env->GetStringUTFChars(overlay, nullptr);
    if (patch) {
        const bool available = dc4::bridge_directory(std::filesystem::u8path(patch) / "MES");
        env->ReleaseStringUTFChars(overlay, patch);
        if (available) return JNI_TRUE;
    }
    dc4::unmount_bridge();
    return JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_org_dc4engine_BridgeClient_unmount(JNIEnv*, jobject) {
    dc4::unmount_bridge();
}
