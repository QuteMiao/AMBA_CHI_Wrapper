/**
 * @file chi_wrapper.cpp
 * @brief CHI Wrapper公共接口实现
 */

#include "chi_wrapper.h"
#include "chi_wrapper_impl.h"

namespace chi_wrapper {

//=============================================================================
// CHI Wrapper公共接口包装
//=============================================================================

CHIWrapper::CHIWrapper(const WrapperConfig& config)
    : impl_(std::make_unique<CHIWrapperImpl>(config)) {}

CHIWrapper::~CHIWrapper() = default;

bool CHIWrapper::initialize() {
    return impl_->initialize();
}

void CHIWrapper::shutdown() {
    impl_->shutdown();
}

bool CHIWrapper::is_ready() const {
    return impl_->is_ready();
}

// 读取操作
TransactionResult CHIWrapper::read_no_snp(Address addr, size_t size) {
    return impl_->read_no_snp(addr, size);
}

TransactionResult CHIWrapper::read_shared(Address addr, size_t size) {
    return impl_->read_shared(addr, size);
}

TransactionResult CHIWrapper::read_unique(Address addr, size_t size) {
    return impl_->read_unique(addr, size);
}

TransactionResult CHIWrapper::read_once(Address addr, size_t size) {
    return impl_->read_once(addr, size);
}

TransactionResult CHIWrapper::read_clean(Address addr, size_t size) {
    return impl_->read_clean(addr, size);
}

// 写入操作
TransactionResult CHIWrapper::write_no_snp(Address addr, const std::vector<uint8_t>& data) {
    return impl_->write_no_snp(addr, data);
}

TransactionResult CHIWrapper::write_unique(Address addr, const std::vector<uint8_t>& data) {
    return impl_->write_unique(addr, data);
}

TransactionResult CHIWrapper::write_back(Address addr, const std::vector<uint8_t>& data) {
    return impl_->write_back(addr, data);
}

TransactionResult CHIWrapper::copy_back(Address addr, const std::vector<uint8_t>& data) {
    return impl_->copy_back(addr, data);
}

// 原子操作
TransactionResult CHIWrapper::atomic_add(Address addr, uint64_t value) {
    return impl_->atomic_add(addr, value);
}

TransactionResult CHIWrapper::atomic_cas(Address addr, uint64_t compare, uint64_t swap) {
    return impl_->atomic_cas(addr, compare, swap);
}

TransactionResult CHIWrapper::atomic_load_clr(Address addr, uint64_t mask) {
    return impl_->atomic_load_clr(addr, mask);
}

TransactionResult CHIWrapper::atomic_xor(Address addr, uint64_t value) {
    return impl_->atomic_xor(addr, value);
}

// 数据less操作
TransactionResult CHIWrapper::clean_unique(Address addr) {
    return impl_->clean_unique(addr);
}

TransactionResult CHIWrapper::make_unique(Address addr) {
    return impl_->make_unique(addr);
}

TransactionResult CHIWrapper::evict(Address addr) {
    return impl_->evict(addr);
}

TransactionResult CHIWrapper::clean_shared(Address addr) {
    return impl_->clean_shared(addr);
}

TransactionResult CHIWrapper::clean_invalid(Address addr) {
    return impl_->clean_invalid(addr);
}

// Stash操作
TransactionResult CHIWrapper::stash_once_unique(Address addr, NodeID target_node) {
    return impl_->stash_once_unique(addr, target_node);
}

TransactionResult CHIWrapper::stash_once_shared(Address addr, NodeID target_node) {
    return impl_->stash_once_shared(addr, target_node);
}

// DVM操作
TransactionResult CHIWrapper::dvm_op(Address addr, uint32_t dvm_type) {
    return impl_->dvm_op(addr, dvm_type);
}

// 异步操作
TransactionID CHIWrapper::read_async(const TransactionConfig& config, 
                                     CompletionCallback callback) {
    return impl_->read_async(config, callback);
}

TransactionID CHIWrapper::write_async(const TransactionConfig& config,
                                     const std::vector<uint8_t>& data,
                                     CompletionCallback callback) {
    return impl_->write_async(config, data, callback);
}

TransactionResult CHIWrapper::wait_for_completion(TransactionID txn_id, 
                                                  uint32_t timeout_ms) {
    return impl_->wait_for_completion(txn_id, timeout_ms);
}

bool CHIWrapper::cancel_transaction(TransactionID txn_id) {
    return impl_->cancel_transaction(txn_id);
}

// 回调管理
void CHIWrapper::set_completion_callback(CompletionCallback callback) {
    completion_callback_ = callback;
}

void CHIWrapper::set_error_callback(ErrorCallback callback) {
    error_callback_ = callback;
}

void CHIWrapper::set_data_callback(DataCallback callback) {
    data_callback_ = callback;
}

// 配置管理
bool CHIWrapper::switch_active_module(CHIModuleType module_type) {
    return impl_->switch_active_module(module_type);
}

CHIModuleType CHIWrapper::get_active_module() const {
    return impl_->get_active_module();
}

WrapperConfig CHIWrapper::get_config() const {
    return impl_->get_config();
}

void CHIWrapper::update_config(const WrapperConfig& config) {
    impl_->update_config(config);
}

// 统计和诊断
WrapperStatistics CHIWrapper::get_statistics() const {
    return impl_->get_statistics();
}

void CHIWrapper::reset_statistics() {
    impl_->reset_statistics();
}

std::shared_ptr<TransactionTrace> CHIWrapper::get_transaction_trace(TransactionID txn_id) {
    return impl_->get_transaction_trace(txn_id);
}

std::vector<std::shared_ptr<TransactionTrace>> CHIWrapper::get_all_traces() const {
    return impl_->get_all_traces();
}

void CHIWrapper::export_traces(const std::string& filename) const {
    auto traces = impl_->get_all_traces();
    
    std::ofstream file(filename);
    if (!file.is_open()) {
        throw WrapperException("Failed to open trace file: " + filename);
    }
    
    file << "TransactionID,Type,Address,Size,Module,Status,Latency(us),Error\n";
    
    for (const auto& trace : traces) {
        auto latency = std::chrono::duration_cast<std::chrono::microseconds>(
            trace->end_time - trace->start_time).count();
        
        file << trace->txn_id << ","
             << static_cast<int>(trace->type) << ","
             << "0x" << std::hex << trace->address << std::dec << ","
             << trace->size << ","
             << static_cast<int>(trace->executed_on_module) << ","
             << static_cast<int>(trace->status) << ","
             << latency << ","
             << "\"" << trace->error_detail << "\"\n";
    }
    
    file.close();
}

bool CHIWrapper::self_test() const {
    return impl_->self_test();
}

size_t CHIWrapper::get_pending_count() const {
    return impl_->get_pending_count();
}

//=============================================================================
// 工厂函数实现
//=============================================================================

std::unique_ptr<CHIWrapper> create_wrapper(const WrapperConfig& config) {
    return std::make_unique<CHIWrapper>(config);
}

std::vector<CHIModuleType> get_available_modules() {
    return {
        CHIModuleType::MODULE_A,
        CHIModuleType::MODULE_B
    };
}

} // namespace chi_wrapper
