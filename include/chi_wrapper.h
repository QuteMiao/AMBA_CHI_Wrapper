/**
 * @file chi_wrapper.h
 * @brief CHI Wrapper统一接口 - 桥接不同CHI实现
 * @note 提供统一的API来访问不同的CHI协议实现
 */

#ifndef CHI_WRAPPER_H
#define CHI_WRAPPER_H

#include "chi_common.h"
#include <mutex>
#include <shared_mutex>
#include <unordered_map>

namespace chi_wrapper {

//=============================================================================
// Wrapper异常类型
//=============================================================================
class WrapperException : public std::runtime_error {
public:
    WrapperException(const std::string& msg, const std::string& module_name = "")
        : std::runtime_error(msg), module_name_(module_name) {}
    
    const std::string& get_module_name() const { return module_name_; }
    
private:
    std::string module_name_;
};

class ModuleNotFoundException : public WrapperException {
public:
    ModuleNotFoundException(const std::string& module_name)
        : WrapperException("CHI module not found: " + module_name, module_name) {}
};

class TransactionException : public WrapperException {
public:
    TransactionException(const std::string& msg, TransactionID txn_id)
        : WrapperException(msg), txn_id_(txn_id) {}
    
    TransactionID get_transaction_id() const { return txn_id_; }
    
private:
    TransactionID txn_id_;
};

class TimeoutException : public TransactionException {
public:
    TimeoutException(TransactionID txn_id)
        : TransactionException("Transaction timeout", txn_id) {}
};

class ProtocolException : public WrapperException {
public:
    ProtocolException(const std::string& msg, const std::string& module = "")
        : WrapperException("Protocol error: " + msg, module) {}
};

//=============================================================================
// 支持的CHI模块类型
//=============================================================================
enum class CHIModuleType {
    MODULE_A,   // 模块A (回调风格)
    MODULE_B    // 模块B (Promise/Future风格)
};

//=============================================================================
// Wrapper配置
//=============================================================================
struct WrapperConfig {
    CHIModuleType primary_module;
    CHIModuleType backup_module;
    bool enable_fallback;           // 主模块失败时切换到备份
    bool enable_logging;
    uint32_t default_timeout_ms;
    size_t max_pending_transactions;
    bool strict_protocol_checking;
    
    WrapperConfig()
        : primary_module(CHIModuleType::MODULE_A),
          backup_module(CHIModuleType::MODULE_B),
          enable_fallback(true),
          enable_logging(true),
          default_timeout_ms(1000),
          max_pending_transactions(256),
          strict_protocol_checking(true) {}
};

//=============================================================================
// 事务追踪信息
//=============================================================================
struct TransactionTrace {
    TransactionID txn_id;
    TransactionType type;
    Address address;
    size_t size;
    CHIModuleType executed_on_module;
    std::chrono::steady_clock::time_point start_time;
    std::chrono::steady_clock::time_point end_time;
    ResponseStatus status;
    std::string error_detail;
};

//=============================================================================
// 统计信息
//=============================================================================
struct WrapperStatistics {
    uint64_t total_transactions;
    uint64_t successful_transactions;
    uint64_t failed_transactions;
    uint64_t retry_transactions;
    uint64_t timeout_transactions;
    uint64_t module_switches;
    uint64_t total_latency_ns;
    std::unordered_map<TransactionType, uint64_t> txn_type_counts;
};

//=============================================================================
// CHI Wrapper主接口
//=============================================================================
class CHIWrapper {
public:
    explicit CHIWrapper(const WrapperConfig& config);
    ~CHIWrapper();
    
    //============================================================================
    // 初始化
    //============================================================================
    bool initialize();
    void shutdown();
    bool is_ready() const;
    
    //============================================================================
    // 同步读取操作 (统一接口)
    //============================================================================
    
    /**
     * @brief 无探查读取
     * @param addr 目标地址
     * @param size 读取字节数
     * @return 读取的数据
     */
    TransactionResult read_no_snp(Address addr, size_t size);
    
    /**
     * @brief 读取共享数据
     * @param addr 目标地址
     * @param size 读取字节数
     * @return 读取的数据
     */
    TransactionResult read_shared(Address addr, size_t size);
    
    /**
     * @brief 读取独占数据
     * @param addr 目标地址
     * @param size 读取字节数
     * @return 读取的数据
     */
    TransactionResult read_unique(Address addr, size_t size);
    
    /**
     * @brief 读取一次（不分配到缓存）
     * @param addr 目标地址
     * @param size 读取字节数
     * @return 读取的数据
     */
    TransactionResult read_once(Address addr, size_t size);
    
    /**
     * @brief 读取干净数据
     * @param addr 目标地址
     * @param size 读取字节数
     * @return 读取的数据
     */
    TransactionResult read_clean(Address addr, size_t size);
    
    //============================================================================
    // 同步写入操作 (统一接口)
    //============================================================================
    
    /**
     * @brief 无探查写入（部分）
     * @param addr 目标地址
     * @param data 写入数据
     * @return 操作结果
     */
    TransactionResult write_no_snp(Address addr, const std::vector<uint8_t>& data);
    
    /**
     * @brief 独占写入
     * @param addr 目标地址
     * @param data 写入数据
     * @return 操作结果
     */
    TransactionResult write_unique(Address addr, const std::vector<uint8_t>& data);
    
    /**
     * @brief 回写
     * @param addr 目标地址
     * @param data 写入数据
     * @return 操作结果
     */
    TransactionResult write_back(Address addr, const std::vector<uint8_t>& data);
    
    /**
     * @brief 拷贝回写
     * @param addr 目标地址
     * @param data 写入数据
     * @return 操作结果
     */
    TransactionResult copy_back(Address addr, const std::vector<uint8_t>& data);
    
    //============================================================================
    // 原子操作 (统一接口)
    //============================================================================
    
    /**
     * @brief 原子加法
     * @param addr 目标地址
     * @param value 加数值
     * @return 原始值
     */
    TransactionResult atomic_add(Address addr, uint64_t value);
    
    /**
     * @brief 原子比较并交换
     * @param addr 目标地址
     * @param compare 比较值
     * @param swap 交换值
     * @return 原始值
     */
    TransactionResult atomic_cas(Address addr, uint64_t compare, uint64_t swap);
    
    /**
     * @brief 原子加载清除
     * @param addr 目标地址
     * @param mask 清除掩码
     * @return 原始值
     */
    TransactionResult atomic_load_clr(Address addr, uint64_t mask);
    
    /**
     * @brief 原子异或
     * @param addr 目标地址
     * @param value 异或值
     * @return 原始值
     */
    TransactionResult atomic_xor(Address addr, uint64_t value);
    
    //============================================================================
    // 数据less操作 (统一接口)
    //============================================================================
    
    /**
     * @brief 清理并唯一化
     * @param addr 目标地址
     * @return 操作结果
     */
    TransactionResult clean_unique(Address addr);
    
    /**
     * @brief 使缓存行唯一
     * @param addr 目标地址
     * @return 操作结果
     */
    TransactionResult make_unique(Address addr);
    
    /**
     * @brief 驱逐缓存行
     * @param addr 目标地址
     * @return 操作结果
     */
    TransactionResult evict(Address addr);
    
    /**
     * @brief 清理共享
     * @param addr 目标地址
     * @return 操作结果
     */
    TransactionResult clean_shared(Address addr);
    
    /**
     * @brief 清理并无效化
     * @param addr 目标地址
     * @return 操作结果
     */
    TransactionResult clean_invalid(Address addr);
    
    //============================================================================
    // Stash操作 (统一接口)
    //============================================================================
    
    /**
     * @brief Stash一次独占
     * @param addr 目标地址
     * @param target_node 目标节点
     * @return 操作结果
     */
    TransactionResult stash_once_unique(Address addr, NodeID target_node);
    
    /**
     * @brief Stash一次共享
     * @param addr 目标地址
     * @param target_node 目标节点
     * @return 操作结果
     */
    TransactionResult stash_once_shared(Address addr, NodeID target_node);
    
    //============================================================================
    // DVM操作 (统一接口)
    //============================================================================
    
    /**
     * @brief 分布式虚拟内存操作
     * @param addr 目标地址
     * @param dvm_type DVM操作类型
     * @return 操作结果
     */
    TransactionResult dvm_op(Address addr, uint32_t dvm_type);
    
    //============================================================================
    // 异步操作接口
    //============================================================================
    
    /**
     * @brief 异步读取
     * @param config 事务配置
     * @param callback 完成回调
     * @return 事务ID
     */
    TransactionID read_async(const TransactionConfig& config, 
                             CompletionCallback callback);
    
    /**
     * @brief 异步写入
     * @param config 事务配置
     * @param data 写入数据
     * @param callback 完成回调
     * @return 事务ID
     */
    TransactionID write_async(const TransactionConfig& config,
                              const std::vector<uint8_t>& data,
                              CompletionCallback callback);
    
    /**
     * @brief 等待事务完成
     * @param txn_id 事务ID
     * @param timeout_ms 超时时间（毫秒）
     * @return 操作结果
     */
    TransactionResult wait_for_completion(TransactionID txn_id, 
                                         uint32_t timeout_ms = 1000);
    
    /**
     * @brief 取消事务
     * @param txn_id 事务ID
     * @return 是否成功取消
     */
    bool cancel_transaction(TransactionID txn_id);
    
    //============================================================================
    // 回调管理
    //============================================================================
    void set_completion_callback(CompletionCallback callback);
    void set_error_callback(ErrorCallback callback);
    void set_data_callback(DataCallback callback);
    
    //============================================================================
    // 配置管理
    //============================================================================
    
    /**
     * @brief 切换活动模块
     * @param module_type 目标模块类型
     * @return 是否切换成功
     */
    bool switch_active_module(CHIModuleType module_type);
    
    /**
     * @brief 获取当前活动模块
     * @return 当前模块类型
     */
    CHIModuleType get_active_module() const;
    
    /**
     * @brief 获取wrapper配置
     * @return 配置副本
     */
    WrapperConfig get_config() const;
    
    /**
     * @brief 更新配置
     * @param config 新配置
     */
    void update_config(const WrapperConfig& config);
    
    //============================================================================
    // 诊断和统计
    //============================================================================
    
    /**
     * @brief 获取统计信息
     * @return 统计信息
     */
    WrapperStatistics get_statistics() const;
    
    /**
     * @brief 重置统计信息
     */
    void reset_statistics();
    
    /**
     * @brief 获取事务追踪信息
     * @param txn_id 事务ID
     * @return 追踪信息
     */
    std::shared_ptr<TransactionTrace> get_transaction_trace(TransactionID txn_id);
    
    /**
     * @brief 获取所有追踪信息
     * @return 追踪信息列表
     */
    std::vector<std::shared_ptr<TransactionTrace>> get_all_traces() const;
    
    /**
     * @brief 导出追踪日志
     * @param filename 文件名
     */
    void export_traces(const std::string& filename) const;
    
    /**
     * @brief 自检
     * @return 是否通过自检
     */
    bool self_test() const;
    
    /**
     * @brief 获取待处理事务数
     * @return 待处理事务数
     */
    size_t get_pending_count() const;

private:
    // 内部辅助方法
    TransactionID generate_transaction_id();
    void validate_transaction(const TransactionConfig& config);
    void update_statistics(const TransactionTrace& trace);
    void log_transaction(const std::string& message);
    
    // 模块转换
    TransactionResult execute_on_module_a(std::function<chi_module_a::HandleA()> func);
    TransactionResult execute_on_module_b(std::function<bool()> func);
    
    // 成员变量
    WrapperConfig config_;
    mutable std::shared_mutex mutex_;
    bool initialized_;
    CHIModuleType active_module_;
    
    // 底层模块指针
    std::unique_ptr<chi_module_a::CHIModuleA> module_a_;
    std::unique_ptr<chi_module_b::CHIModuleB> module_b_;
    
    // 事务管理
    std::atomic<TransactionID> next_txn_id_{0};
    std::unordered_map<TransactionID, std::shared_ptr<TransactionTrace>> traces_;
    std::unordered_map<TransactionID, TransactionResult> pending_results_;
    std::condition_variable_any result_cv_;
    
    // 回调
    CompletionCallback completion_callback_;
    ErrorCallback error_callback_;
    DataCallback data_callback_;
    
    // 统计
    WrapperStatistics statistics_;
    mutable std::mutex stats_mutex_;
    
    // 日志
    void log_info(const std::string& msg);
    void log_error(const std::string& msg);
    void log_warning(const std::string& msg);
};

//=============================================================================
// 工厂函数
//=============================================================================

/**
 * @brief 创建Wrapper实例
 * @param config Wrapper配置
 * @return Wrapper智能指针
 */
std::unique_ptr<CHIWrapper> create_wrapper(const WrapperConfig& config = WrapperConfig());

/**
 * @brief 获取可用模块列表
 * @return 模块类型列表
 */
std::vector<CHIModuleType> get_available_modules();

} // namespace chi_wrapper

#endif // CHI_WRAPPER_H
