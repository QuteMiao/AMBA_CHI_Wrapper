/**
 * @file chi_module_b.h
 * @brief CHI模块B接口定义 - 模拟第二个CHI实现
 * @note 这是一个假设的模块B接口，使用不同的API风格（异步Promise风格）
 */

#ifndef CHI_MODULE_B_H
#define CHI_MODULE_B_H

#include "chi_common.h"
#include <future>
#include <queue>

namespace chi_module_b {

//=============================================================================
// 模块B特有的错误码
//=============================================================================
enum class ModuleBStatus : int {
    SUCCESS = 0,
    PENDING = 1,
    TIMEOUT = -0x100,
    BUFFER_OVERFLOW = -0x101,
    ILLEGAL_ADDRESS = -0x102,
    PROTOCOL_VIOLATION = -0x103,
    RESOURCE_EXHAUSTED = -0x104,
    CANCELLED = -0x105
};

//=============================================================================
// 模块B特有的事务属性
//=============================================================================
struct TransactionAttributes {
    bool prefetch_hint = false;
    bool early_ack = false;
    bool link_credit = false;
    uint8_t traffic_class = 0;
    uint16_t vnet = 0;
};

//=============================================================================
// 模块B事务上下文
//=============================================================================
class TransactionContext {
public:
    virtual ~TransactionContext() = default;
    virtual uint32_t get_id() const = 0;
    virtual bool is_complete() const = 0;
    virtual ModuleBStatus get_status() const = 0;
    virtual void cancel() = 0;
};

//=============================================================================
// 模块B Promise类型
//=============================================================================
template<typename T>
using PromiseB = std::promise<T>;

template<typename T>
using FutureB = std::future<T>;

//=============================================================================
// 模块B配置结构
//=============================================================================
struct ModuleBConfig {
    std::string instance_name;
    uint8_t port_id;
    uint16_t max_txn_id;
    size_t data_buffer_depth;
    bool out_of_order_ok;
    bool snoop_filter_enable;
    ModuleBConfig() 
        : instance_name("CHI_B"),
          port_id(0),
          max_txn_id(256),
          data_buffer_depth(64),
          out_of_order_ok(true),
          snoop_filter_enable(true) {}
};

//=============================================================================
// 模块B主接口类 (Promise/Future风格)
//=============================================================================
class CHIModuleB {
public:
    explicit CHIModuleB(const ModuleBConfig& config);
    ~CHIModuleB();
    
    // 禁止拷贝
    CHIModuleB(const CHIModuleB&) = delete;
    CHIModuleB& operator=(const CHIModuleB&) = delete;
    
    // 初始化和关闭
    bool startup();
    void cleanup();
    bool is_ready() const;
    
    //============================================================================
    // Promise/Future风格的异步接口
    //============================================================================
    
    // 读取操作
    FutureB<std::vector<uint8_t>> read_no_snoop(Address addr, size_t size);
    FutureB<std::vector<uint8_t>> read_shared(Address addr, size_t size);
    FutureB<std::vector<uint8_t>> read_unique(Address addr, size_t size);
    FutureB<std::vector<uint8_t>> read_once(Address addr, size_t size);
    FutureB<std::vector<uint8_t>> read_clean(Address addr, size_t size);
    
    // 写入操作
    FutureB<bool> write_no_snoop(Address addr, const std::vector<uint8_t>& data);
    FutureB<bool> write_unique(Address addr, const std::vector<uint8_t>& data);
    FutureB<bool> write_back(Address addr, const std::vector<uint8_t>& data);
    FutureB<bool> copy_back(Address addr, const std::vector<uint8_t>& data);
    
    // 原子操作
    FutureB<uint64_t> atomic_load_add(Address addr, uint64_t value);
    FutureB<uint64_t> atomic_load_clr(Address addr, uint64_t mask);
    FutureB<uint64_t> atomic_cas(Address addr, uint64_t compare, uint64_t swap);
    
    // 数据less操作
    FutureB<bool> clean_unique(Address addr);
    FutureB<bool> make_unique(Address addr);
    FutureB<bool> evict(Address addr);
    FutureB<bool> clean_shared(Address addr);
    
    // Stash操作
    FutureB<bool> stash_once_unique(Address addr, NodeID target_node);
    FutureB<bool> stash_once_shared(Address addr, NodeID target_node);
    
    // DVM操作
    FutureB<bool> dvm_operation(Address addr, uint32_t dvm_type);
    
    //============================================================================
    // 回调风格的同步接口（备用）
    //============================================================================
    
    template<typename Callback>
    void read_no_snoop_sync(Address addr, size_t size, Callback&& cb);
    
    template<typename Callback>
    void write_unique_sync(Address addr, const std::vector<uint8_t>& data, Callback&& cb);
    
    //============================================================================
    // 事务控制
    //============================================================================
    void wait_for_completion(uint32_t txn_id, uint32_t timeout_ms = 1000);
    void abort_transaction(uint32_t txn_id);
    std::vector<uint32_t> get_pending_transactions();
    
    // 批量操作支持
    void read_no_snoop_burst(
        const std::vector<std::pair<Address, size_t>>& requests,
        std::function<void(Address, const std::vector<uint8_t>&)> callback
    );
    
    //============================================================================
    // 配置和状态
    //============================================================================
    void set_transaction_attributes(const TransactionAttributes& attrs);
    TransactionAttributes get_transaction_attributes() const;
    
    uint32_t get_active_transaction_count() const;
    uint32_t get_completed_transaction_count() const;
    uint32_t get_failed_transaction_count() const;
    
    // 诊断
    void dump_statistics() const;
    bool self_check() const;

private:
    ModuleBConfig config_;
    bool ready_;
    TransactionAttributes current_attrs_;
    
    // 内部事务ID生成器
    uint32_t next_txn_id();
    std::atomic<uint32_t> txn_counter_{0};
    
    // 活跃事务跟踪
    std::map<uint32_t, std::shared_ptr<TransactionContext>> active_txns_;
    mutable std::mutex txn_mutex_;
};

//=============================================================================
// 模板方法实现
//=============================================================================
template<typename Callback>
void CHIModuleB::read_no_snoop_sync(Address addr, size_t size, Callback&& cb) {
    auto future = read_no_snoop(addr, size);
    try {
        auto data = future.get();
        cb(data);
    } catch (const std::exception& e) {
        cb(std::vector<uint8_t>{});
    }
}

template<typename Callback>
void CHIModuleB::write_unique_sync(Address addr, const std::vector<uint8_t>& data, Callback&& cb) {
    auto future = write_unique(addr, data);
    try {
        bool success = future.get();
        cb(success);
    } catch (const std::exception& e) {
        cb(false);
    }
}

} // namespace chi_module_b

#endif // CHI_MODULE_B_H
