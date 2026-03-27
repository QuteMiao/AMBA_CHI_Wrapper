# CHI Wrapper设计文档

## 一、项目概述

### 1.1 背景

在实际项目中，经常需要集成或切换不同的第三方CHI（Coherent Hub Interface）协议实现模块。每个模块可能有不同的API风格、错误处理机制和功能特性。为了简化上层应用的开发，我们需要创建一个统一的Wrapper层来桥接这些不同的实现。

### 1.2 目标

1. **统一API接口**：提供一致的API给上层应用
2. **协议转换**：处理不同模块间的协议差异
3. **透明切换**：支持在运行时切换底层模块
4. **错误处理**：提供统一的错误处理和报告
5. **性能监控**：追踪和统计事务性能

### 1.3 设计原则

- **最小惊讶原则**：Wrapper的API应该直观易用
- **向后兼容**：不影响现有模块的使用方式
- **可扩展性**：容易添加新的底层模块
- **类型安全**：充分利用C++的类型系统
- **线程安全**：支持多线程环境下的安全访问

---

## 二、架构设计

### 2.1 整体架构

```
┌─────────────────────────────────────────────┐
│         上层应用 (Application)              │
│   - 直接调用Wrapper的统一API                 │
│   - 无需关心底层模块差异                     │
└────────────────────┬────────────────────────┘
                     │ 统一接口
                     ▼
┌─────────────────────────────────────────────┐
│        CHI Wrapper (chi_wrapper)           │
│   - API统一化                                │
│   - 事务管理                                │
│   - 错误处理                                │
│   - 统计和追踪                              │
│   - 模块切换                                │
└────────┬─────────────────────────┬──────────┘
         │                         │
         ▼                         ▼
┌──────────────────┐    ┌──────────────────┐
│   Module A       │    │   Module B       │
│ (chi_module_a)   │    │ (chi_module_b)   │
│                  │    │                  │
│ - 回调风格API    │    │ - Promise风格API │
│ - Handle管理     │    │ - Future异步     │
└──────────────────┘    └──────────────────┘
```

### 2.2 分层结构

#### 公共接口层（chi_wrapper.h）

这是Wrapper对外提供的统一API，定义了：

- 统一的事务类型枚举
- 统一的请求/响应数据结构
- 同步和异步操作接口
- 配置和统计接口

#### 实现层（chi_wrapper_impl.h/cpp）

具体的实现逻辑，包括：

- API转换函数
- 事务ID管理
- 回调和Promise转换
- 错误码转换
- 统计收集

#### 适配层（模块实现）

每个底层模块的具体实现：

- **Module A**: 回调驱动，Handle管理
- **Module B**: Promise/Future驱动，异步操作

---

## 三、核心组件

### 3.1 公共类型（chi_common.h）

#### 事务类型枚举

```cpp
enum class TransactionType {
    READ_NO_SNP,
    READ_SHARED,
    READ_UNIQUE,
    WRITE_UNIQUE,
    ATOMIC_ADD,
    ATOMIC_CAS,
    // ... 更多类型
};
```

#### 事务配置

```cpp
struct TransactionConfig {
    TransactionType type;
    Address address;
    size_t size;
    TransactionID txn_id;
    NodeID src_id, tgt_id;
    MemoryAttributes mem_attrs;
    uint8_t qos;
};
```

#### 事务结果

```cpp
struct TransactionResult {
    ResponseStatus status;
    TransactionID txn_id;
    std::vector<uint8_t> data;
    CacheState cache_state;
    std::string error_message;
};
```

### 3.2 Wrapper配置

```cpp
struct WrapperConfig {
    CHIModuleType primary_module;      // 主模块
    CHIModuleType backup_module;        // 备份模块
    bool enable_fallback;              // 启用失败切换
    uint32_t default_timeout_ms;       // 默认超时
    size_t max_pending_transactions;   // 最大待处理事务
    bool enable_logging;               // 启用日志
    bool strict_protocol_checking;     // 严格协议检查
};
```

### 3.3 追踪和统计

#### 事务追踪

```cpp
struct TransactionTrace {
    TransactionID txn_id;
    TransactionType type;
    Address address;
    CHIModuleType executed_on_module;
    std::chrono::steady_clock::time_point start_time;
    std::chrono::steady_clock::time_point end_time;
    ResponseStatus status;
    std::string error_detail;
};
```

#### 统计数据

```cpp
struct WrapperStatistics {
    uint64_t total_transactions;
    uint64_t successful_transactions;
    uint64_t failed_transactions;
    uint64_t retry_transactions;
    uint64_t total_latency_ns;
    std::unordered_map<TransactionType, uint64_t> txn_type_counts;
};
```

---

## 四、API转换策略

### 4.1 Module A → Wrapper

Module A使用**回调风格**和**Handle管理**：

```cpp
// Module A API (回调风格)
HandleA read_no_snp(uint64_t addr, uint32_t size, uint64_t user_data);

// Wrapper实现
TransactionResult CHIWrapperImpl::read_no_snp(Address addr, size_t size) {
    // 生成Wrapper事务ID
    TransactionID txn_id = generate_transaction_id();
    
    // 调用Module A API，传入Wrapper事务ID作为user_data
    auto handle = module_a_->read_no_snp(addr, size, txn_id);
    
    // 等待或轮询完成
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    
    // 转换结果
    TransactionResult result;
    result.txn_id = txn_id;
    result.status = ResponseStatus::SUCCESS;
    // ... 其他字段转换
    
    return result;
}
```

### 4.2 Module B → Wrapper

Module B使用**Promise/Future风格**：

```cpp
// Module B API (Promise风格)
FutureB<std::vector<uint8_t>> read_no_snoop(Address addr, size_t size);

// Wrapper实现
TransactionResult CHIWrapperImpl::read_no_snp(Address addr, size_t size) {
    TransactionID txn_id = generate_transaction_id();
    
    // 调用Module B API
    auto future = module_b_->read_no_snoop(addr, size);
    
    // 阻塞等待结果
    auto data = future.get();
    
    // 转换结果
    TransactionResult result;
    result.txn_id = txn_id;
    result.data = std::move(data);
    result.status = ResponseStatus::SUCCESS;
    
    return result;
}
```

### 4.3 不匹配的事务类型

有些事务在一个模块中不支持，需要**模拟或组合**：

```cpp
// Wrapper实现 - Module A没有直接的AtomicXor
TransactionResult CHIWrapperImpl::atomic_xor(Address addr, uint64_t value) {
    if (active_module_ == CHIModuleType::MODULE_A) {
        // Module A: 使用CAS模拟
        auto handle = module_a_->atomic_cas(addr, 0, value, txn_id);
        // ...
    } else {
        // Module B: 使用读-修改-写模拟
        auto read_future = module_b_->read_no_snoop(addr, 8);
        auto read_data = read_future.get();
        uint64_t original = /* extract from read_data */;
        uint64_t new_value = original ^ value;
        
        auto write_future = module_b_->write_unique(addr, new_value_data);
        write_future.get();
        // ...
    }
}
```

---

## 五、错误处理机制

### 5.1 错误类型映射

| Wrapper错误 | Module A错误 | Module B错误 |
|------------|-------------|-------------|
| SUCCESS | OK | SUCCESS |
| RETRY | RESOURCE_BUSY | RESOURCE_EXHAUSTED |
| ERR_DECODE | PROTOCOL_ERROR | ILLEGAL_ADDRESS |
| ERR_ALIGN | INVALID_ADDR | ILLEGAL_ADDRESS |
| FAILURE | TIMEOUT | TIMEOUT |

### 5.2 异常层次

```
std::exception
  └── CHIException (status字段)
        ├── CHITimeoutException
        └── CHIRetryException

WrapperException
  ├── ModuleNotFoundException
  ├── TransactionException
  │     └── TimeoutException
  └── ProtocolException
```

### 5.3 使用示例

```cpp
try {
    wrapper->read_no_snp(invalid_addr, size);
} catch (const ProtocolException& e) {
    // 地址格式错误
    log_error("Protocol violation: " + std::string(e.what()));
} catch (const TimeoutException& e) {
    // 超时处理
    handle_timeout(e.get_transaction_id());
} catch (const std::exception& e) {
    // 通用错误
    log_error("Unexpected error: " + std::string(e.what()));
}
```

---

## 六、事务管理

### 6.1 事务ID生成

使用原子计数器生成唯一事务ID：

```cpp
TransactionID CHIWrapperImpl::generate_transaction_id() {
    return next_txn_id_++;
}
```

### 6.2 异步事务处理

```cpp
TransactionID CHIWrapperImpl::read_async(const TransactionConfig& config,
                                         CompletionCallback callback) {
    TransactionID txn_id = generate_transaction_id();
    
    // 创建追踪记录
    auto trace = std::make_shared<TransactionTrace>();
    trace->txn_id = txn_id;
    trace->start_time = std::chrono::steady_clock::now();
    traces_[txn_id] = trace;
    
    // 启动异步线程
    std::thread([this, txn_id, config, callback, trace]() {
        // 执行同步读取
        TransactionResult result = read_no_snp(config.address, config.size);
        
        // 更新追踪信息
        trace->end_time = std::chrono::steady_clock::now();
        trace->status = result.status;
        update_statistics(*trace);
        
        // 调用回调
        if (callback) {
            callback(result);
        }
    }).detach();
    
    return txn_id;
}
```

### 6.3 等待完成

```cpp
TransactionResult CHIWrapperImpl::wait_for_completion(TransactionID txn_id,
                                                       uint32_t timeout_ms) {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    auto deadline = std::chrono::steady_clock::now() + 
                   std::chrono::milliseconds(timeout_ms);
    
    while (pending_results_.find(txn_id) == pending_results_.end()) {
        if (std::chrono::steady_clock::now() > deadline) {
            return create_timeout_result(txn_id);
        }
        result_cv_.wait_until(lock, deadline);
    }
    
    auto result = pending_results_[txn_id];
    pending_results_.erase(txn_id);
    return result;
}
```

---

## 七、模块切换机制

### 7.1 切换策略

```cpp
bool CHIWrapperImpl::switch_active_module(CHIModuleType module_type) {
    if (module_type == active_module_) {
        return true;  // 已经是目标模块
    }
    
    // 检查目标模块是否可用
    bool target_available = false;
    if (module_type == CHIModuleType::MODULE_A) {
        target_available = (module_a_ && module_a_->is_initialized());
    } else if (module_type == CHIModuleType::MODULE_B) {
        target_available = (module_b_ && module_b_->is_ready());
    }
    
    if (!target_available) {
        log_error("Target module not available");
        return false;
    }
    
    // 执行切换
    active_module_ = module_type;
    log_info("Switched to module: " + module_type_to_string(module_type));
    
    return true;
}
```

### 7.2 故障转移

```cpp
TransactionResult CHIWrapperImpl::execute_with_fallback(
    std::function<TransactionResult()> primary_func,
    std::function<TransactionResult()> backup_func) {
    
    try {
        // 尝试主模块
        return primary_func();
    } catch (const std::exception& e) {
        if (config_.enable_fallback) {
            log_warning("Primary module failed, trying backup");
            statistics_.module_switches++;
            
            // 切换到备份模块
            CHIModuleType original = active_module_;
            switch_active_module(config_.backup_module);
            
            try {
                auto result = backup_func();
                switch_active_module(original);  // 恢复
                return result;
            } catch (...) {
                switch_active_module(original);  // 恢复
                throw;
            }
        } else {
            throw;
        }
    }
}
```

---

## 八、统计和追踪

### 8.1 统计收集

```cpp
void CHIWrapperImpl::update_statistics(const TransactionTrace& trace) {
    std::lock_guard<std::mutex> lock(stats_mutex_);
    
    statistics_.total_transactions++;
    
    if (trace.status == ResponseStatus::SUCCESS) {
        statistics_.successful_transactions++;
    } else if (trace.status == ResponseStatus::RETRY) {
        statistics_.retry_transactions++;
    } else {
        statistics_.failed_transactions++;
    }
    
    // 计算延迟
    auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(
        trace.end_time - trace.start_time).count();
    statistics_.total_latency_ns += duration;
    
    // 按类型统计
    statistics_.txn_type_counts[trace.type]++;
}
```

### 8.2 追踪导出

```cpp
void CHIWrapperImpl::export_traces(const std::string& filename) {
    std::ofstream file(filename);
    file << "TransactionID,Type,Address,Size,Module,Status,Latency,Error\n";
    
    for (const auto& pair : traces_) {
        const auto& trace = pair.second;
        
        file << trace->txn_id << ","
             << transaction_type_to_string(trace->type) << ","
             << "0x" << std::hex << trace->address << std::dec << ","
             << trace->size << ","
             << module_type_to_string(trace->executed_on_module) << ","
             << response_status_to_string(trace->status) << ","
             << calculate_latency_us(trace) << ","
             << "\"" << trace->error_detail << "\"\n";
    }
    
    file.close();
}
```

---

## 九、性能考虑

### 9.1 线程安全

使用**读写锁**保护共享资源：

```cpp
mutable std::shared_mutex mutex_;

// 读操作 - 共享锁
bool is_ready() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return /* ... */;
}

// 写操作 - 独占锁
bool switch_active_module(CHIModuleType module_type) {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    // ...
}
```

### 9.2 异步操作

对于高吞吐量场景，优先使用异步API：

```cpp
// 好的做法：异步发起多个请求
std::vector<TransactionID> txn_ids;
for (int i = 0; i < 100; i++) {
    txn_ids.push_back(wrapper->read_async(config[i], callback));
}

// 等待所有完成
for (auto txn_id : txn_ids) {
    auto result = wrapper->wait_for_completion(txn_id);
    // 处理结果
}
```

### 9.3 批量操作

Module B支持批量读取：

```cpp
std::vector<std::pair<Address, size_t>> requests = {
    {0x1000, 64},
    {0x1100, 64},
    {0x1200, 64}
};

module_b_->read_no_snoop_burst(requests, [](Address addr, const auto& data) {
    // 处理每个响应
});
```

---

## 十、使用示例

### 10.1 初始化和基本操作

```cpp
#include "chi_wrapper.h"

int main() {
    // 创建Wrapper
    chi_wrapper::WrapperConfig config;
    config.primary_module = chi_wrapper::CHIModuleType::MODULE_A;
    auto wrapper = chi_wrapper::create_wrapper(config);
    
    // 初始化
    if (!wrapper->initialize()) {
        std::cerr << "初始化失败" << std::endl;
        return 1;
    }
    
    // 读取
    auto result = wrapper->read_no_snp(0x1000, 64);
    if (result.is_success()) {
        process_data(result.data);
    }
    
    // 写入
    std::vector<uint8_t> data(64, 0xAB);
    wrapper->write_unique(0x2000, data);
    
    // 原子操作
    auto atomic_result = wrapper->atomic_add(0x3000, 100);
    
    // 统计
    auto stats = wrapper->get_statistics();
    std::cout << "成功率: " 
              << (100.0 * stats.successful_transactions / stats.total_transactions)
              << "%" << std::endl;
    
    wrapper->shutdown();
    return 0;
}
```

### 10.2 异步编程模式

```cpp
void async_read_example(chi_wrapper::CHIWrapper& wrapper) {
    chi::TransactionConfig config;
    config.type = chi::TransactionType::READ_SHARED;
    config.address = 0x1000;
    config.size = 64;
    config.qos = 15;
    
    // 设置回调
    wrapper.set_completion_callback([](const chi::TransactionResult& result) {
        if (result.is_success()) {
            std::cout << "异步读取完成，数据大小: " << result.data.size() << std::endl;
        } else {
            std::cerr << "异步读取失败: " << result.error_message << std::endl;
        }
    });
    
    // 发起异步请求
    chi::TransactionID txn_id = wrapper.read_async(config, nullptr);
    std::cout << "请求已提交，事务ID: " << txn_id << std::endl;
    
    // 执行其他任务...
    do_other_work();
    
    // 可选：显式等待完成
    auto result = wrapper.wait_for_completion(txn_id, 1000);
    if (result.is_success()) {
        process_data(result.data);
    }
}
```

---

## 十一、测试策略

### 11.1 单元测试

每个事务类型的独立测试：

```cpp
void test_read_operations(CHIWrapper& wrapper) {
    Address test_addr = 0x1000;
    size_t test_size = 64;
    
    // 测试各种读取类型
    assert(wrapper.read_no_snp(test_addr, test_size).is_success());
    assert(wrapper.read_shared(test_addr, test_size).is_success());
    assert(wrapper.read_unique(test_addr, test_size).is_success());
    // ...
}
```

### 11.2 集成测试

模块切换和故障转移测试：

```cpp
void test_module_switching() {
    auto wrapper = create_wrapper(config);
    wrapper->initialize();
    
    // 测试模块A
    wrapper->switch_active_module(CHIModuleType::MODULE_A);
    assert(wrapper->read_no_snp(0x1000, 64).is_success());
    
    // 切换到模块B
    wrapper->switch_active_module(CHIModuleType::MODULE_B);
    assert(wrapper->read_no_snp(0x1000, 64).is_success());
    
    // 测试故障转移
    config.enable_fallback = true;
    // 模拟模块B失败，应该自动切换到A
}
```

### 11.3 性能测试

```cpp
void performance_test() {
    const int NUM_OPS = 10000;
    
    auto start = std::chrono::high_resolution_clock::now();
    
    for (int i = 0; i < NUM_OPS; i++) {
        wrapper->read_no_snp(0x1000 + i, 64);
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    std::cout << "平均延迟: " << (duration.count() / NUM_OPS) << " us" << std::endl;
    std::cout << "吞吐量: " << (NUM_OPS * 1000000.0 / duration.count()) << " ops/s" << std::endl;
}
```

---

## 十二、扩展指南

### 12.1 添加新的事务类型

1. 在 `chi_common.h` 中添加事务类型枚举值
2. 在 `chi_wrapper_impl.h/cpp` 中添加转换实现
3. 更新相关的转换函数和错误处理

### 12.2 添加新的底层模块

1. 创建新的模块接口头文件（如 `chi_module_c.h`）
2. 实现模块的具体API
3. 在 `WrapperConfig` 中添加新的模块类型
4. 在 `chi_wrapper_impl.cpp` 中：
   - 添加模块指针成员
   - 实现初始化逻辑
   - 添加模块切换逻辑
   - 添加API转换函数

### 12.3 自定义回调处理

```cpp
class CustomCallbackHandler : public chi_module_a::IModuleACallback {
public:
    void on_complete(HandleA handle, const ModuleAResponse& resp) override {
        // 自定义完成处理
        results_[handle] = resp;
        cv_.notify_one();
    }
    
    void on_data(HandleA handle, const uint8_t* data, uint32_t size) override {
        // 自定义数据处理
    }
    
    void on_error(HandleA handle, ModuleAErrorCode error) override {
        // 自定义错误处理
        errors_[handle] = error;
    }
    
private:
    std::map<HandleA, ModuleAResponse> results_;
    std::map<HandleA, ModuleAErrorCode> errors_;
    std::condition_variable cv_;
};
```

---

## 十三、注意事项

### 13.1 地址对齐

CHI协议要求大多数事务的地址必须是缓存行对齐的（64字节）：

```cpp
if (addr % 64 != 0) {
    throw ProtocolException("Address must be cache-line aligned");
}
```

### 13.2 数据大小限制

单个事务的数据大小通常有限制：

```cpp
if (size > 64 * 4) {  // 通常最大256字节
    throw ProtocolException("Transaction size too large");
}
```

### 13.3 超时设置

根据系统负载调整超时时间：

```cpp
config.default_timeout_ms = 1000;  // 1秒，适合大多数场景
// 对于关键任务，可能需要更短的超时
// 对于批量操作，可能需要更长的超时
```

### 13.4 线程安全

Wrapper本身是线程安全的，但：

- 回调中不要销毁Wrapper对象
- 避免在回调中调用阻塞操作
- 使用`wait_for_completion`时设置合理的超时

---

## 十四、总结

CHI Wrapper提供了一个强大而灵活的抽象层，使得上层应用可以透明地使用不同的CHI协议实现。通过统一的API、完善的错误处理、全面的统计追踪和灵活的模块切换机制，Wrapper大大简化了多模块CHI系统的集成工作。

**主要优势**：

1. ✅ 统一API，降低学习成本
2. ✅ 支持模块热切换
3. ✅ 完善的错误处理
4. ✅ 全面的性能统计
5. ✅ 事务追踪能力
6. ✅ 线程安全设计
7. ✅ 可扩展架构

**适用场景**：

- 需要集成多个CHI实现的系统
- 需要在运行时切换CHI协议的场景
- 需要统一监控和追踪的复杂系统
- 研究和教学目的

---

*文档版本: 1.0*
*创建日期: 2025年*
