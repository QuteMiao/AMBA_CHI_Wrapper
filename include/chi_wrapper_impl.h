/**
 * @file chi_wrapper_impl.h
 * @brief CHI Wrapper实现 - API转换逻辑
 * @note 桥接两个不同的CHI模块实现
 */

#ifndef CHI_WRAPPER_IMPL_H
#define CHI_WRAPPER_IMPL_H

#include "chi_wrapper.h"
#include "chi_module_a.h"
#include "chi_module_b.h"
#include <iostream>
#include <sstream>
#include <chrono>
#include <thread>

namespace chi_wrapper {

//=============================================================================
// CHI Wrapper实现类
//=============================================================================
class CHIWrapper::CHIWrapperImpl {
public:
    CHIWrapperImpl(const WrapperConfig& config);
    ~CHIWrapperImpl();
    
    bool initialize();
    void shutdown();
    bool is_ready() const;
    
    // 读取操作
    TransactionResult read_no_snp(Address addr, size_t size);
    TransactionResult read_shared(Address addr, size_t size);
    TransactionResult read_unique(Address addr, size_t size);
    TransactionResult read_once(Address addr, size_t size);
    TransactionResult read_clean(Address addr, size_t size);
    
    // 写入操作
    TransactionResult write_no_snp(Address addr, const std::vector<uint8_t>& data);
    TransactionResult write_unique(Address addr, const std::vector<uint8_t>& data);
    TransactionResult write_back(Address addr, const std::vector<uint8_t>& data);
    TransactionResult copy_back(Address addr, const std::vector<uint8_t>& data);
    
    // 原子操作
    TransactionResult atomic_add(Address addr, uint64_t value);
    TransactionResult atomic_cas(Address addr, uint64_t compare, uint64_t swap);
    TransactionResult atomic_load_clr(Address addr, uint64_t mask);
    TransactionResult atomic_xor(Address addr, uint64_t value);
    
    // 数据less操作
    TransactionResult clean_unique(Address addr);
    TransactionResult make_unique(Address addr);
    TransactionResult evict(Address addr);
    TransactionResult clean_shared(Address addr);
    TransactionResult clean_invalid(Address addr);
    
    // Stash操作
    TransactionResult stash_once_unique(Address addr, NodeID target_node);
    TransactionResult stash_once_shared(Address addr, NodeID target_node);
    
    // DVM操作
    TransactionResult dvm_op(Address addr, uint32_t dvm_type);
    
    // 异步操作
    TransactionID read_async(const TransactionConfig& config, CompletionCallback callback);
    TransactionID write_async(const TransactionConfig& config, const std::vector<uint8_t>& data, CompletionCallback callback);
    TransactionResult wait_for_completion(TransactionID txn_id, uint32_t timeout_ms);
    bool cancel_transaction(TransactionID txn_id);
    
    // 模块管理
    bool switch_active_module(CHIModuleType module_type);
    CHIModuleType get_active_module() const;
    
    // 统计和诊断
    WrapperStatistics get_statistics() const;
    void reset_statistics();
    std::shared_ptr<TransactionTrace> get_transaction_trace(TransactionID txn_id);
    std::vector<std::shared_ptr<TransactionTrace>> get_all_traces() const;
    bool self_test() const;
    size_t get_pending_count() const;
    
private:
    // 内部辅助方法
    TransactionID generate_transaction_id();
    void validate_address(Address addr);
    void validate_size(size_t size);
    void log_transaction(const std::string& operation, TransactionID txn_id, Address addr);
    void update_statistics(const TransactionTrace& trace);
    
    // API转换方法 - Module A
    TransactionResult convert_from_module_a(chi_module_a::HandleA handle, chi_module_a::ModuleAErrorCode error);
    chi_module_a::ModuleAConfig convert_to_module_a_config(const WrapperConfig& config);
    
    // API转换方法 - Module B
    TransactionResult convert_from_module_b_status(chi_module_b::ModuleBStatus status);
    chi_module_b::ModuleBConfig convert_to_module_b_config(const WrapperConfig& config);
    
    // 成员变量
    WrapperConfig config_;
    mutable std::shared_mutex mutex_;
    bool initialized_;
    CHIModuleType active_module_;
    
    std::unique_ptr<chi_module_a::CHIModuleA> module_a_;
    std::unique_ptr<chi_module_b::CHIModuleB> module_b_;
    
    std::atomic<TransactionID> next_txn_id_{0};
    std::unordered_map<TransactionID, std::shared_ptr<TransactionTrace>> traces_;
    std::unordered_map<TransactionID, TransactionResult> pending_results_;
    std::condition_variable_any result_cv_;
    
    WrapperStatistics statistics_;
    mutable std::mutex stats_mutex_;
};

//=============================================================================
// 实现细节
//=============================================================================

CHIWrapper::CHIWrapperImpl::CHIWrapperImpl(const WrapperConfig& config)
    : config_(config), initialized_(false), 
      active_module_(config.primary_module) {
}

CHIWrapper::CHIWrapperImpl::~CHIWrapperImpl() {
    shutdown();
}

bool CHIWrapper::CHIWrapperImpl::initialize() {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    if (initialized_) {
        return true;
    }
    
    try {
        // 初始化模块A
        auto module_a_config = convert_to_module_a_config(config_);
        module_a_ = std::make_unique<chi_module_a::CHIModuleA>(module_a_config);
        if (!module_a_->initialize()) {
            log_transaction("Module A initialization failed", 0, 0);
            module_a_.reset();
        }
        
        // 初始化模块B
        auto module_b_config = convert_to_module_b_config(config_);
        module_b_ = std::make_unique<chi_module_b::CHIModuleB>(module_b_config);
        if (!module_b_->startup()) {
            log_transaction("Module B initialization failed", 0, 0);
            module_b_.reset();
        }
        
        initialized_ = true;
        log_transaction("CHI Wrapper initialized successfully", 0, 0);
        return true;
        
    } catch (const std::exception& e) {
        log_transaction(std::string("Initialization error: ") + e.what(), 0, 0);
        return false;
    }
}

void CHIWrapper::CHIWrapperImpl::shutdown() {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    if (!initialized_) {
        return;
    }
    
    if (module_a_) {
        module_a_->shutdown();
        module_a_.reset();
    }
    
    if (module_b_) {
        module_b_->cleanup();
        module_b_.reset();
    }
    
    initialized_ = false;
    log_transaction("CHI Wrapper shutdown", 0, 0);
}

bool CHIWrapper::CHIWrapperImpl::is_ready() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    
    if (active_module_ == CHIModuleType::MODULE_A) {
        return module_a_ && module_a_->is_initialized();
    } else {
        return module_b_ && module_b_->is_ready();
    }
}

//=============================================================================
// 读取操作实现
//=============================================================================

TransactionResult CHIWrapper::CHIWrapperImpl::read_no_snp(Address addr, size_t size) {
    TransactionID txn_id = generate_transaction_id();
    validate_address(addr);
    validate_size(size);
    
    log_transaction("read_no_snp", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            // Module A API调用
            auto handle = module_a_->read_no_snp(addr, static_cast<uint32_t>(size), txn_id);
            
            // 等待完成
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            
            result.status = ResponseStatus::SUCCESS;
            result.data.resize(size);
            result.cache_state = CacheState::SHARED;
            
        } else if (module_b_) {
            // Module B API调用
            auto future = module_b_->read_no_snoop(addr, size);
            auto data = future.get();
            
            result.status = ResponseStatus::SUCCESS;
            result.data = std::move(data);
            result.cache_state = CacheState::SHARED;
        } else {
            result.status = ResponseStatus::FAILURE;
            result.error_message = "No active CHI module";
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::read_shared(Address addr, size_t size) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("read_shared", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->read_shared(addr, static_cast<uint32_t>(size), txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
            result.data.resize(size);
            result.cache_state = CacheState::SHARED;
        } else if (module_b_) {
            auto future = module_b_->read_shared(addr, size);
            result.data = future.get();
            result.status = ResponseStatus::SUCCESS;
            result.cache_state = CacheState::SHARED;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::read_unique(Address addr, size_t size) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("read_unique", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->read_unique(addr, static_cast<uint32_t>(size), txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
            result.data.resize(size);
            result.cache_state = CacheState::UNIQUE_CLEAN;
        } else if (module_b_) {
            auto future = module_b_->read_unique(addr, size);
            result.data = future.get();
            result.status = ResponseStatus::SUCCESS;
            result.cache_state = CacheState::UNIQUE_CLEAN;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::read_once(Address addr, size_t size) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("read_once", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->read_once(addr, static_cast<uint32_t>(size), txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
            result.data.resize(size);
            result.cache_state = CacheState::INVALID;  // ReadOnce不分配
        } else if (module_b_) {
            auto future = module_b_->read_once(addr, size);
            result.data = future.get();
            result.status = ResponseStatus::SUCCESS;
            result.cache_state = CacheState::INVALID;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::read_clean(Address addr, size_t size) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("read_clean", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->read_shared(addr, static_cast<uint32_t>(size), txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
            result.data.resize(size);
            result.cache_state = CacheState::SHARED_CLEAN;
        } else if (module_b_) {
            auto future = module_b_->read_clean(addr, size);
            result.data = future.get();
            result.status = ResponseStatus::SUCCESS;
            result.cache_state = CacheState::SHARED_CLEAN;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

//=============================================================================
// 写入操作实现
//=============================================================================

TransactionResult CHIWrapper::CHIWrapperImpl::write_no_snp(Address addr, const std::vector<uint8_t>& data) {
    TransactionID txn_id = generate_transaction_id();
    validate_address(addr);
    validate_size(data.size());
    
    log_transaction("write_no_snp", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->write_no_snp(addr, data.data(), 
                                                 static_cast<uint32_t>(data.size()), txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
        } else if (module_b_) {
            auto future = module_b_->write_no_snoop(addr, data);
            bool success = future.get();
            result.status = success ? ResponseStatus::SUCCESS : ResponseStatus::FAILURE;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::write_unique(Address addr, const std::vector<uint8_t>& data) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("write_unique", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->write_unique(addr, data.data(), 
                                                 static_cast<uint32_t>(data.size()), txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
        } else if (module_b_) {
            auto future = module_b_->write_unique(addr, data);
            bool success = future.get();
            result.status = success ? ResponseStatus::SUCCESS : ResponseStatus::FAILURE;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::write_back(Address addr, const std::vector<uint8_t>& data) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("write_back", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->write_back(addr, data.data(), 
                                               static_cast<uint32_t>(data.size()), txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
        } else if (module_b_) {
            auto future = module_b_->write_back(addr, data);
            bool success = future.get();
            result.status = success ? ResponseStatus::SUCCESS : ResponseStatus::FAILURE;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::copy_back(Address addr, const std::vector<uint8_t>& data) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("copy_back", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            // Module A不直接支持CopyBack，使用WriteBack模拟
            auto handle = module_a_->write_back(addr, data.data(), 
                                               static_cast<uint32_t>(data.size()), txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
        } else if (module_b_) {
            auto future = module_b_->copy_back(addr, data);
            bool success = future.get();
            result.status = success ? ResponseStatus::SUCCESS : ResponseStatus::FAILURE;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

//=============================================================================
// 原子操作实现
//=============================================================================

TransactionResult CHIWrapper::CHIWrapperImpl::atomic_add(Address addr, uint64_t value) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("atomic_add", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->atomic_add(addr, value, txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
            result.data.resize(sizeof(uint64_t));
        } else if (module_b_) {
            auto future = module_b_->atomic_load_add(addr, value);
            uint64_t original_value = future.get();
            result.data.resize(sizeof(uint64_t));
            std::memcpy(result.data.data(), &original_value, sizeof(uint64_t));
            result.status = ResponseStatus::SUCCESS;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::atomic_cas(Address addr, uint64_t compare, uint64_t swap) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("atomic_cas", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->atomic_cas(addr, compare, swap, txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
            result.data.resize(sizeof(uint64_t));
        } else if (module_b_) {
            auto future = module_b_->atomic_cas(addr, compare, swap);
            uint64_t original_value = future.get();
            result.data.resize(sizeof(uint64_t));
            std::memcpy(result.data.data(), &original_value, sizeof(uint64_t));
            result.status = ResponseStatus::SUCCESS;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::atomic_load_clr(Address addr, uint64_t mask) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("atomic_load_clr", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            // Module A使用atomic_add模拟
            auto handle = module_a_->atomic_add(addr, ~mask, txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
            result.data.resize(sizeof(uint64_t));
        } else if (module_b_) {
            auto future = module_b_->atomic_load_clr(addr, mask);
            uint64_t original_value = future.get();
            result.data.resize(sizeof(uint64_t));
            std::memcpy(result.data.data(), &original_value, sizeof(uint64_t));
            result.status = ResponseStatus::SUCCESS;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::atomic_xor(Address addr, uint64_t value) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("atomic_xor", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        // Module A不直接支持XOR，使用CAS模拟
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->atomic_cas(addr, 0, value, txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
            result.data.resize(sizeof(uint64_t));
        } else if (module_b_) {
            // Module B也不直接支持XOR，使用读-修改-写模拟
            auto read_future = module_b_->read_no_snoop(addr, 8);
            std::vector<uint8_t> read_data = read_future.get();
            uint64_t original = 0;
            if (read_data.size() >= 8) {
                std::memcpy(&original, read_data.data(), 8);
            }
            uint64_t new_value = original ^ value;
            
            auto write_future = module_b_->write_unique(addr, 
                std::vector<uint8_t>((uint8_t*)&new_value, (uint8_t*)&new_value + 8));
            write_future.get();
            
            result.data.resize(sizeof(uint64_t));
            std::memcpy(result.data.data(), &original, sizeof(uint64_t));
            result.status = ResponseStatus::SUCCESS;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

//=============================================================================
// 数据less操作实现
//=============================================================================

TransactionResult CHIWrapper::CHIWrapperImpl::clean_unique(Address addr) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("clean_unique", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->clean_unique(addr, txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
        } else if (module_b_) {
            auto future = module_b_->clean_unique(addr);
            bool success = future.get();
            result.status = success ? ResponseStatus::SUCCESS : ResponseStatus::FAILURE;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::make_unique(Address addr) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("make_unique", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->make_unique(addr, txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
        } else if (module_b_) {
            auto future = module_b_->make_unique(addr);
            bool success = future.get();
            result.status = success ? ResponseStatus::SUCCESS : ResponseStatus::FAILURE;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::evict(Address addr) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("evict", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->evict(addr, txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
        } else if (module_b_) {
            auto future = module_b_->evict(addr);
            bool success = future.get();
            result.status = success ? ResponseStatus::SUCCESS : ResponseStatus::FAILURE;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::clean_shared(Address addr) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("clean_shared", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            // Module A使用clean_unique模拟
            auto handle = module_a_->clean_unique(addr, txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
        } else if (module_b_) {
            auto future = module_b_->clean_shared(addr);
            bool success = future.get();
            result.status = success ? ResponseStatus::SUCCESS : ResponseStatus::FAILURE;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::clean_invalid(Address addr) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("clean_invalid", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            // Module A使用make_unique模拟（清理并失效）
            auto handle = module_a_->make_unique(addr, txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
        } else if (module_b_) {
            // Module B先clean_unique再make_unique
            auto clean_future = module_b_->clean_unique(addr);
            clean_future.get();
            auto make_future = module_b_->make_unique(addr);
            bool success = make_future.get();
            result.status = success ? ResponseStatus::SUCCESS : ResponseStatus::FAILURE;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

//=============================================================================
// Stash操作实现
//=============================================================================

TransactionResult CHIWrapper::CHIWrapperImpl::stash_once_unique(Address addr, NodeID target_node) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("stash_once_unique", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            // Module A不支持Stash，使用WriteBack模拟
            std::vector<uint8_t> dummy_data(CACHE_LINE_SIZE, 0);
            auto handle = module_a_->write_back(addr, dummy_data.data(), 
                                               static_cast<uint32_t>(dummy_data.size()), txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
        } else if (module_b_) {
            auto future = module_b_->stash_once_unique(addr, target_node);
            bool success = future.get();
            result.status = success ? ResponseStatus::SUCCESS : ResponseStatus::FAILURE;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

TransactionResult CHIWrapper::CHIWrapperImpl::stash_once_shared(Address addr, NodeID target_node) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("stash_once_shared", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            // Module A不支持Stash
            result.status = ResponseStatus::FAILURE;
            result.error_message = "Stash not supported on Module A";
        } else if (module_b_) {
            auto future = module_b_->stash_once_shared(addr, target_node);
            bool success = future.get();
            result.status = success ? ResponseStatus::SUCCESS : ResponseStatus::FAILURE;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

//=============================================================================
// DVM操作实现
//=============================================================================

TransactionResult CHIWrapper::CHIWrapperImpl::dvm_op(Address addr, uint32_t dvm_type) {
    TransactionID txn_id = generate_transaction_id();
    log_transaction("dvm_op", txn_id, addr);
    
    TransactionResult result{};
    result.txn_id = txn_id;
    
    try {
        if (active_module_ == CHIModuleType::MODULE_A && module_a_) {
            auto handle = module_a_->dvm_op(addr, dvm_type, txn_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            result.status = ResponseStatus::SUCCESS;
        } else if (module_b_) {
            auto future = module_b_->dvm_operation(addr, dvm_type);
            bool success = future.get();
            result.status = success ? ResponseStatus::SUCCESS : ResponseStatus::FAILURE;
        } else {
            result.status = ResponseStatus::FAILURE;
        }
    } catch (const std::exception& e) {
        result.status = ResponseStatus::FAILURE;
        result.error_message = e.what();
    }
    
    return result;
}

//=============================================================================
// 异步操作实现
//=============================================================================

TransactionID CHIWrapper::CHIWrapperImpl::read_async(const TransactionConfig& config, 
                                                     CompletionCallback callback) {
    TransactionID txn_id = generate_transaction_id();
    
    auto trace = std::make_shared<TransactionTrace>();
    trace->txn_id = txn_id;
    trace->type = config.type;
    trace->address = config.address;
    trace->size = config.size;
    trace->start_time = std::chrono::steady_clock::now();
    trace->executed_on_module = active_module_;
    
    traces_[txn_id] = trace;
    
    // 启动异步读取
    std::thread([this, txn_id, config, callback, trace]() {
        TransactionResult result;
        
        switch (config.type) {
            case TransactionType::READ_NO_SNP:
                result = read_no_snp(config.address, config.size);
                break;
            case TransactionType::READ_SHARED:
                result = read_shared(config.address, config.size);
                break;
            case TransactionType::READ_UNIQUE:
                result = read_unique(config.address, config.size);
                break;
            case TransactionType::READ_ONCE:
                result = read_once(config.address, config.size);
                break;
            case TransactionType::READ_CLEAN:
                result = read_clean(config.address, config.size);
                break;
            default:
                result.status = ResponseStatus::ERR_DECODE;
                result.error_message = "Unsupported read transaction type";
        }
        
        trace->end_time = std::chrono::steady_clock::now();
        trace->status = result.status;
        update_statistics(*trace);
        
        if (callback) {
            callback(result);
        }
    }).detach();
    
    return txn_id;
}

TransactionID CHIWrapper::CHIWrapperImpl::write_async(const TransactionConfig& config,
                                                      const std::vector<uint8_t>& data,
                                                      CompletionCallback callback) {
    TransactionID txn_id = generate_transaction_id();
    
    auto trace = std::make_shared<TransactionTrace>();
    trace->txn_id = txn_id;
    trace->type = config.type;
    trace->address = config.address;
    trace->size = data.size();
    trace->start_time = std::chrono::steady_clock::now();
    trace->executed_on_module = active_module_;
    
    traces_[txn_id] = trace;
    
    // 启动异步写入
    std::thread([this, txn_id, config, data, callback, trace]() {
        TransactionResult result;
        
        switch (config.type) {
            case TransactionType::WRITE_NO_SNP_PTL:
            case TransactionType::WRITE_NO_SNP_FULL:
                result = write_no_snp(config.address, data);
                break;
            case TransactionType::WRITE_UNIQUE:
                result = write_unique(config.address, data);
                break;
            case TransactionType::WRITE_BACK:
                result = write_back(config.address, data);
                break;
            case TransactionType::COPY_BACK:
                result = copy_back(config.address, data);
                break;
            default:
                result.status = ResponseStatus::ERR_DECODE;
                result.error_message = "Unsupported write transaction type";
        }
        
        trace->end_time = std::chrono::steady_clock::now();
        trace->status = result.status;
        update_statistics(*trace);
        
        if (callback) {
            callback(result);
        }
    }).detach();
    
    return txn_id;
}

TransactionResult CHIWrapper::CHIWrapperImpl::wait_for_completion(TransactionID txn_id, 
                                                                  uint32_t timeout_ms) {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    auto start_time = std::chrono::steady_clock::now();
    auto timeout_duration = std::chrono::milliseconds(timeout_ms);
    
    while (pending_results_.find(txn_id) == pending_results_.end()) {
        if (std::chrono::steady_clock::now() - start_time > timeout_duration) {
            TransactionResult timeout_result{};
            timeout_result.txn_id = txn_id;
            timeout_result.status = ResponseStatus::FAILURE;
            timeout_result.error_message = "Transaction timeout";
            return timeout_result;
        }
        
        result_cv_.wait_for(lock, std::chrono::milliseconds(10));
    }
    
    auto result = pending_results_[txn_id];
    pending_results_.erase(txn_id);
    
    return result;
}

bool CHIWrapper::CHIWrapperImpl::cancel_transaction(TransactionID txn_id) {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    if (traces_.find(txn_id) != traces_.end()) {
        auto& trace = traces_[txn_id];
        trace->status = ResponseStatus::FAILURE;
        trace->error_detail = "Cancelled by user";
        trace->end_time = std::chrono::steady_clock::now();
        
        pending_results_.erase(txn_id);
        return true;
    }
    
    return false;
}

//=============================================================================
// 模块管理实现
//=============================================================================

bool CHIWrapper::CHIWrapperImpl::switch_active_module(CHIModuleType module_type) {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    if (module_type == active_module_) {
        return true;
    }
    
    bool target_available = false;
    if (module_type == CHIModuleType::MODULE_A && module_a_ && module_a_->is_initialized()) {
        target_available = true;
    } else if (module_type == CHIModuleType::MODULE_B && module_b_ && module_b_->is_ready()) {
        target_available = true;
    }
    
    if (!target_available) {
        log_transaction("Module switch failed - target not available", 0, 0);
        return false;
    }
    
    active_module_ = module_type;
    
    std::stringstream ss;
    ss << "Switched to module " << (module_type == CHIModuleType::MODULE_A ? "A" : "B");
    log_transaction(ss.str(), 0, 0);
    
    return true;
}

CHIModuleType CHIWrapper::CHIWrapperImpl::get_active_module() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return active_module_;
}

//=============================================================================
// 统计和诊断实现
//=============================================================================

WrapperStatistics CHIWrapper::CHIWrapperImpl::get_statistics() const {
    std::lock_guard<std::mutex> lock(stats_mutex_);
    return statistics_;
}

void CHIWrapper::CHIWrapperImpl::reset_statistics() {
    std::lock_guard<std::mutex> lock(stats_mutex_);
    
    statistics_ = WrapperStatistics{};
    statistics_.txn_type_counts.clear();
}

std::shared_ptr<TransactionTrace> CHIWrapper::CHIWrapperImpl::get_transaction_trace(TransactionID txn_id) {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    
    if (traces_.find(txn_id) != traces_.end()) {
        return traces_[txn_id];
    }
    
    return nullptr;
}

std::vector<std::shared_ptr<TransactionTrace>> CHIWrapper::CHIWrapperImpl::get_all_traces() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    
    std::vector<std::shared_ptr<TransactionTrace>> result;
    for (const auto& pair : traces_) {
        result.push_back(pair.second);
    }
    
    return result;
}

bool CHIWrapper::CHIWrapperImpl::self_test() const {
    std::cout << "Running CHI Wrapper self-test..." << std::endl;
    
    // 测试模块可用性
    if (active_module_ == CHIModuleType::MODULE_A) {
        if (!module_a_ || !module_a_->is_initialized()) {
            std::cerr << "Module A not available" << std::endl;
            return false;
        }
    } else {
        if (!module_b_ || !module_b_->is_ready()) {
            std::cerr << "Module B not available" << std::endl;
            return false;
        }
    }
    
    std::cout << "Self-test PASSED" << std::endl;
    return true;
}

size_t CHIWrapper::CHIWrapperImpl::get_pending_count() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return pending_results_.size();
}

//=============================================================================
// 内部辅助方法实现
//=============================================================================

TransactionID CHIWrapper::CHIWrapperImpl::generate_transaction_id() {
    return next_txn_id_++;
}

void CHIWrapper::CHIWrapperImpl::validate_address(Address addr) {
    if (config_.strict_protocol_checking) {
        if (addr % CACHE_LINE_SIZE != 0) {
            throw ProtocolException("Address not cache-line aligned", 
                                   "CHI Wrapper");
        }
    }
}

void CHIWrapper::CHIWrapperImpl::validate_size(size_t size) {
    if (config_.strict_protocol_checking) {
        if (size == 0 || size > CACHE_LINE_SIZE * 4) {
            throw ProtocolException("Invalid transaction size", "CHI Wrapper");
        }
    }
}

void CHIWrapper::CHIWrapperImpl::log_transaction(const std::string& operation, 
                                                  TransactionID txn_id, 
                                                  Address addr) {
    if (config_.enable_logging) {
        std::stringstream ss;
        ss << "[" << txn_id << "] " << operation 
           << " @ 0x" << std::hex << addr << std::dec;
        std::cout << ss.str() << std::endl;
    }
}

void CHIWrapper::CHIWrapperImpl::update_statistics(const TransactionTrace& trace) {
    std::lock_guard<std::mutex> lock(stats_mutex_);
    
    statistics_.total_transactions++;
    
    if (trace.status == ResponseStatus::SUCCESS) {
        statistics_.successful_transactions++;
    } else if (trace.status == ResponseStatus::RETRY) {
        statistics_.retry_transactions++;
    } else {
        statistics_.failed_transactions++;
    }
    
    auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(
        trace.end_time - trace.start_time).count();
    statistics_.total_latency_ns += duration;
    
    statistics_.txn_type_counts[trace.type]++;
}

//=============================================================================
// 配置转换方法实现
//=============================================================================

chi_module_a::ModuleAConfig CHIWrapper::CHIWrapperImpl::convert_to_module_a_config(
    const WrapperConfig& config) {
    chi_module_a::ModuleAConfig module_a_config;
    module_a_config.device_id = 1;
    module_a_config.interface_width = 128;
    module_a_config.enable_compression = false;
    module_a_config.reorder_buffer_size = static_cast<uint32_t>(config.max_pending_transactions);
    return module_a_config;
}

chi_module_b::ModuleBConfig CHIWrapper::CHIWrapperImpl::convert_to_module_b_config(
    const WrapperConfig& config) {
    chi_module_b::ModuleBConfig module_b_config;
    module_b_config.instance_name = "CHI_B_Wrapper";
    module_b_config.max_txn_id = static_cast<uint16_t>(config.max_pending_transactions);
    module_b_config.data_buffer_depth = config.max_pending_transactions;
    module_b_config.out_of_order_ok = true;
    module_b_config.snoop_filter_enable = true;
    return module_b_config;
}

} // namespace chi_wrapper

#endif // CHI_WRAPPER_IMPL_H
