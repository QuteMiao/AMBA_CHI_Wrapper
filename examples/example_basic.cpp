/**
 * @file example_basic.cpp
 * @brief CHI Wrapper基本使用示例
 */

#include "chi_wrapper.h"
#include <iostream>
#include <thread>
#include <chrono>

using namespace chi;
using namespace chi_wrapper;

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "    CHI Wrapper Basic Usage Example" << std::endl;
    std::cout << "========================================" << std::endl;
    
    // 创建Wrapper
    WrapperConfig config;
    config.enable_logging = true;
    config.strict_protocol_checking = true;
    
    auto wrapper = create_wrapper(config);
    
    // 初始化
    std::cout << "\n[1] Initializing Wrapper..." << std::endl;
    if (!wrapper->initialize()) {
        std::cerr << "Failed to initialize" << std::endl;
        return 1;
    }
    std::cout << "✓ Wrapper initialized" << std::endl;
    
    // 基本读取
    std::cout << "\n[2] Basic Read Operations..." << std::endl;
    
    Address read_addr = 0x1000;
    auto read_result = wrapper->read_no_snp(read_addr, 64);
    
    if (read_result.is_success()) {
        std::cout << "✓ Read successful (txn_id=" << read_result.txn_id << ")" << std::endl;
        std::cout << "  Data size: " << read_result.data.size() << " bytes" << std::endl;
        std::cout << "  Cache state: " << static_cast<int>(read_result.cache_state) << std::endl;
    } else {
        std::cout << "✗ Read failed: " << read_result.error_message << std::endl;
    }
    
    // 基本写入
    std::cout << "\n[3] Basic Write Operations..." << std::endl;
    
    Address write_addr = 0x2000;
    std::vector<uint8_t> write_data(64, 0xAB);
    auto write_result = wrapper->write_unique(write_addr, write_data);
    
    if (write_result.is_success()) {
        std::cout << "✓ Write successful (txn_id=" << write_result.txn_id << ")" << std::endl;
    } else {
        std::cout << "✗ Write failed: " << write_result.error_message << std::endl;
    }
    
    // 原子操作
    std::cout << "\n[4] Atomic Operations..." << std::endl;
    
    Address atomic_addr = 0x3000;
    
    // Atomic Add
    auto add_result = wrapper->atomic_add(atomic_addr, 100);
    std::cout << "  AtomicAdd: " << (add_result.is_success() ? "✓" : "✗") << std::endl;
    
    // Atomic CAS
    auto cas_result = wrapper->atomic_cas(atomic_addr, 100, 200);
    std::cout << "  AtomicCAS: " << (cas_result.is_success() ? "✓" : "✗") << std::endl;
    
    // 数据less操作
    std::cout << "\n[5] Dataless Operations..." << std::endl;
    
    Address cache_addr = 0x4000;
    
    auto clean_result = wrapper->clean_unique(cache_addr);
    std::cout << "  CleanUnique: " << (clean_result.is_success() ? "✓" : "✗") << std::endl;
    
    auto evict_result = wrapper->evict(cache_addr);
    std::cout << "  Evict: " << (evict_result.is_success() ? "✓" : "✗") << std::endl;
    
    // 异步操作示例
    std::cout << "\n[6] Asynchronous Operations..." << std::endl;
    
    TransactionConfig async_config;
    async_config.type = TransactionType::READ_SHARED;
    async_config.address = 0x5000;
    async_config.size = 64;
    async_config.qos = 15;
    
    // 设置回调
    wrapper->set_completion_callback([](const TransactionResult& result) {
        std::cout << "  [Callback] Transaction " << result.txn_id;
        std::cout << " completed" << std::endl;
    });
    
    // 发起异步请求
    TransactionID async_txn_id = wrapper->read_async(async_config, nullptr);
    std::cout << "  Started async read (txn_id=" << async_txn_id << ")" << std::endl;
    
    // 模拟其他工作
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    
    // 统计信息
    std::cout << "\n[7] Statistics..." << std::endl;
    
    auto stats = wrapper->get_statistics();
    std::cout << "  Total transactions: " << stats.total_transactions << std::endl;
    std::cout << "  Successful: " << stats.successful_transactions << std::endl;
    std::cout << "  Failed: " << stats.failed_transactions << std::endl;
    
    if (stats.total_transactions > 0) {
        double avg_latency = static_cast<double>(stats.total_latency_ns) / 
                           stats.total_transactions / 1000.0;
        std::cout << "  Average latency: " << avg_latency << " us" << std::endl;
    }
    
    // 模块切换
    std::cout << "\n[8] Module Switching..." << std::endl;
    
    CHIModuleType current = wrapper->get_active_module();
    std::cout << "  Current module: " << (current == CHIModuleType::MODULE_A ? "A" : "B") << std::endl;
    
    CHIModuleType target = (current == CHIModuleType::MODULE_A) ? 
                          CHIModuleType::MODULE_B : CHIModuleType::MODULE_A;
    
    if (wrapper->switch_active_module(target)) {
        std::cout << "  ✓ Switched to module: " 
                  << (target == CHIModuleType::MODULE_A ? "A" : "B") << std::endl;
        
        // 验证在新模块上操作
        auto test_result = wrapper->read_no_snp(0x6000, 64);
        std::cout << "  ✓ Operation on new module: " 
                  << (test_result.is_success() ? "Success" : "Failed") << std::endl;
        
        // 切换回来
        wrapper->switch_active_module(current);
    }
    
    // 清理
    std::cout << "\n[9] Cleanup..." << std::endl;
    wrapper->shutdown();
    std::cout << "✓ Wrapper shut down" << std::endl;
    
    std::cout << "\n========================================" << std::endl;
    std::cout << "    Example Completed Successfully" << std::endl;
    std::cout << "========================================" << std::endl;
    
    return 0;
}
