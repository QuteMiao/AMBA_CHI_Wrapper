/**
 * @file chi_module_a.h
 * @brief CHI模块A接口定义 - 模拟第一个CHI实现
 * @note 这是一个假设的模块A接口，使用不同的API风格
 */

#ifndef CHI_MODULE_A_H
#define CHI_MODULE_A_H

#include "chi_common.h"

namespace chi_module_a {

//=============================================================================
// 模块A特有的错误码
//=============================================================================
enum class ModuleAErrorCode : int {
    OK = 0,
    TIMEOUT = -1,
    BUFFER_FULL = -2,
    INVALID_ADDR = -3,
    PROTOCOL_ERROR = -4,
    RESOURCE_BUSY = -5
};

//=============================================================================
// 模块A特有的配置结构
//=============================================================================
struct ModuleAConfig {
    uint32_t device_id;
    uint32_t interface_width;
    bool enable_compression;
    uint32_t reorder_buffer_size;
    ModuleAConfig() 
        : device_id(0), 
          interface_width(128),
          enable_compression(false),
          reorder_buffer_size(32) {}
};

//=============================================================================
// 模块A事务句柄
//=============================================================================
using HandleA = uint64_t;

//=============================================================================
// 模块A特有的数据结构
//=============================================================================
struct ModuleARequest {
    uint32_t opcode;          // 模块A特定的opcode
    uint64_t address;
    uint32_t size;
    uint64_t user_data;
    HandleA handle;
};

struct ModuleAResponse {
    ModuleAErrorCode error;
    uint64_t data_ptr;        // 外部数据缓冲区指针
    uint32_t data_size;
    uint64_t user_data;
};

//=============================================================================
// 模块A回调接口
//=============================================================================
class IModuleACallback {
public:
    virtual ~IModuleACallback() = default;
    virtual void on_complete(HandleA handle, const ModuleAResponse& resp) = 0;
    virtual void on_data(HandleA handle, const uint8_t* data, uint32_t size) = 0;
    virtual void on_error(HandleA handle, ModuleAErrorCode error) = 0;
};

//=============================================================================
// 模块A主接口类
//=============================================================================
class CHIModuleA {
public:
    explicit CHIModuleA(const ModuleAConfig& config);
    ~CHIModuleA();
    
    // 禁止拷贝
    CHIModuleA(const CHIModuleA&) = delete;
    CHIModuleA& operator=(const CHIModuleA&) = delete;
    
    // 初始化和关闭
    bool initialize();
    void shutdown();
    bool is_initialized() const;
    
    // 读取操作 (模块A风格)
    HandleA read_no_snp(uint64_t addr, uint32_t size, uint64_t user_data);
    HandleA read_shared(uint64_t addr, uint32_t size, uint64_t user_data);
    HandleA read_unique(uint64_t addr, uint32_t size, uint64_t user_data);
    HandleA read_once(uint64_t addr, uint32_t size, uint64_t user_data);
    
    // 写入操作 (模块A风格)
    HandleA write_no_snp(uint64_t addr, const uint8_t* data, uint32_t size, uint64_t user_data);
    HandleA write_unique(uint64_t addr, const uint8_t* data, uint32_t size, uint64_t user_data);
    HandleA write_back(uint64_t addr, const uint8_t* data, uint32_t size, uint64_t user_data);
    
    // 原子操作 (模块A风格)
    HandleA atomic_add(uint64_t addr, uint64_t value, uint64_t user_data);
    HandleA atomic_cas(uint64_t addr, uint64_t compare, uint64_t swap, uint64_t user_data);
    
    // 数据less操作 (模块A风格)
    HandleA clean_unique(uint64_t addr, uint64_t user_data);
    HandleA make_unique(uint64_t addr, uint64_t user_data);
    HandleA evict(uint64_t addr, uint64_t user_data);
    
    // DVM操作
    HandleA dvm_op(uint64_t addr, uint32_t dvm_type, uint64_t user_data);
    
    // 轮询和处理
    void poll();
    void process_completions();
    
    // 回调注册
    void register_callback(IModuleACallback* callback);
    
    // 配置查询
    uint32_t get_pending_count() const;
    uint32_t get_max_pending() const { return config_.reorder_buffer_size; }
    
    // 错误查询
    const char* error_to_string(ModuleAErrorCode error) const;

private:
    ModuleAConfig config_;
    bool initialized_;
    IModuleACallback* callback_;
    HandleA next_handle_;
};

} // namespace chi_module_a

#endif // CHI_MODULE_A_H
