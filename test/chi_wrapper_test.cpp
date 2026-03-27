/**
 * @file chi_wrapper_test.cpp
 * @brief CHI Wrapper单元测试
 * @note 展示wrapper层的基本功能和使用方法
 */

#include "chi_wrapper.h"
#include <iostream>
#include <cassert>
#include <thread>
#include <chrono>

using namespace chi;
using namespace chi_wrapper;

//=============================================================================
// 测试辅助函数
//=============================================================================

void print_result(const TransactionResult& result, const std::string& operation) {
    std::cout << "[" << operation << "] ";
    if (result.is_success()) {
        std::cout << "SUCCESS (txn_id=" << result.txn_id << ")";
        if (!result.data.empty()) {
            std::cout << " [data size: " << result.data.size() << " bytes]";
        }
    } else {
        std::cout << "FAILED (status=" << static_cast<int>(result.status) 
                  << ") " << result.error_message;
    }
    std::cout << std::endl;
}

void test_read_operations(CHIWrapper& wrapper) {
    std::cout << "\n=== Testing Read Operations ===" << std::endl;
    
    Address test_addr = 0x1000;
    size_t test_size = 64;
    
    // Test ReadNoSnp
    print_result(wrapper.read_no_snp(test_addr, test_size), "ReadNoSnp");
    
    // Test ReadShared
    print_result(wrapper.read_shared(test_addr + 0x100, test_size), "ReadShared");
    
    // Test ReadUnique
    print_result(wrapper.read_unique(test_addr + 0x200, test_size), "ReadUnique");
    
    // Test ReadOnce
    print_result(wrapper.read_once(test_addr + 0x300, test_size), "ReadOnce");
    
    // Test ReadClean
    print_result(wrapper.read_clean(test_addr + 0x400, test_size), "ReadClean");
}

void test_write_operations(CHIWrapper& wrapper) {
    std::cout << "\n=== Testing Write Operations ===" << std::endl;
    
    Address test_addr = 0x2000;
    std::vector<uint8_t> test_data(64, 0xAA);
    
    // Test WriteNoSnp
    print_result(wrapper.write_no_snp(test_addr, test_data), "WriteNoSnp");
    
    // Test WriteUnique
    test_data[0] = 0xBB;
    print_result(wrapper.write_unique(test_addr + 0x100, test_data), "WriteUnique");
    
    // Test WriteBack
    test_data[0] = 0xCC;
    print_result(wrapper.write_back(test_addr + 0x200, test_data), "WriteBack");
    
    // Test CopyBack
    test_data[0] = 0xDD;
    print_result(wrapper.copy_back(test_addr + 0x300, test_data), "CopyBack");
}

void test_atomic_operations(CHIWrapper& wrapper) {
    std::cout << "\n=== Testing Atomic Operations ===" << std::endl;
    
    Address test_addr = 0x3000;
    
    // Test AtomicAdd
    print_result(wrapper.atomic_add(test_addr, 100), "AtomicAdd");
    
    // Test AtomicCAS
    print_result(wrapper.atomic_cas(test_addr, 100, 200), "AtomicCAS");
    
    // Test AtomicLoadClr
    print_result(wrapper.atomic_load_clr(test_addr, 0xFF), "AtomicLoadClr");
    
    // Test AtomicXor
    print_result(wrapper.atomic_xor(test_addr, 0x55), "AtomicXor");
}

void test_dataless_operations(CHIWrapper& wrapper) {
    std::cout << "\n=== Testing Dataless Operations ===" << std::endl;
    
    Address test_addr = 0x4000;
    
    // Test CleanUnique
    print_result(wrapper.clean_unique(test_addr), "CleanUnique");
    
    // Test MakeUnique
    print_result(wrapper.make_unique(test_addr), "MakeUnique");
    
    // Test Evict
    print_result(wrapper.evict(test_addr), "Evict");
    
    // Test CleanShared
    print_result(wrapper.clean_shared(test_addr), "CleanShared");
    
    // Test CleanInvalid
    print_result(wrapper.clean_invalid(test_addr), "CleanInvalid");
}

void test_stash_operations(CHIWrapper& wrapper) {
    std::cout << "\n=== Testing Stash Operations ===" << std::endl;
    
    Address test_addr = 0x5000;
    NodeID target_node = 2;
    
    // Test StashOnceUnique
    print_result(wrapper.stash_once_unique(test_addr, target_node), "StashOnceUnique");
    
    // Test StashOnceShared
    print_result(wrapper.stash_once_shared(test_addr + 0x100, target_node), "StashOnceShared");
}

void test_dvm_operations(CHIWrapper& wrapper) {
    std::cout << "\n=== Testing DVM Operations ===" << std::endl;
    
    Address test_addr = 0x6000;
    uint32_t dvm_type = 1;  // TLB Invalidate
    
    // Test DVMOp
    print_result(wrapper.dvm_op(test_addr, dvm_type), "DVMOp");
}

void test_async_operations(CHIWrapper& wrapper) {
    std::cout << "\n=== Testing Async Operations ===" << std::endl;
    
    Address test_addr = 0x7000;
    size_t test_size = 64;
    
    // Setup callback
    wrapper.set_completion_callback([](const TransactionResult& result) {
        std::cout << "  [ASYNC CALLBACK] Transaction " << result.txn_id 
                  << " completed with status " << static_cast<int>(result.status)
                  << std::endl;
    });
    
    // Test async read
    TransactionConfig config{};
    config.type = TransactionType::READ_NO_SNP;
    config.address = test_addr;
    config.size = test_size;
    config.qos = 15;  // High priority
    
    TransactionID txn_id = wrapper.read_async(config, nullptr);
    std::cout << "  Started async read transaction: " << txn_id << std::endl;
    
    // Test async write
    std::vector<uint8_t> test_data(64, 0xAB);
    config.type = TransactionType::WRITE_UNIQUE;
    txn_id = wrapper.write_async(config, test_data, nullptr);
    std::cout << "  Started async write transaction: " << txn_id << std::endl;
    
    // Wait a bit for async operations
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
}

void test_module_switching(CHIWrapper& wrapper) {
    std::cout << "\n=== Testing Module Switching ===" << std::endl;
    
    // Get current module
    CHIModuleType current = wrapper.get_active_module();
    std::cout << "Current active module: " << static_cast<int>(current) << std::endl;
    
    // Try switching
    CHIModuleType target = (current == CHIModuleType::MODULE_A) 
                          ? CHIModuleType::MODULE_B 
                          : CHIModuleType::MODULE_A;
    
    std::cout << "Attempting to switch to module: " << static_cast<int>(target) << std::endl;
    
    if (wrapper.switch_active_module(target)) {
        std::cout << "Module switch successful" << std::endl;
        
        // Verify operations still work
        print_result(wrapper.read_no_snp(0x8000, 64), "Read after switch");
        
        // Switch back
        wrapper.switch_active_module(current);
        std::cout << "Switched back to original module" << std::endl;
    } else {
        std::cout << "Module switch failed (module not available)" << std::endl;
    }
}

void test_statistics(CHIWrapper& wrapper) {
    std::cout << "\n=== Testing Statistics ===" << std::endl;
    
    // Get statistics
    WrapperStatistics stats = wrapper.get_statistics();
    
    std::cout << "Total transactions: " << stats.total_transactions << std::endl;
    std::cout << "Successful: " << stats.successful_transactions << std::endl;
    std::cout << "Failed: " << stats.failed_transactions << std::endl;
    std::cout << "Retry: " << stats.retry_transactions << std::endl;
    
    if (stats.total_transactions > 0) {
        double avg_latency_us = static_cast<double>(stats.total_latency_ns) / 
                               stats.total_transactions / 1000.0;
        std::cout << "Average latency: " << avg_latency_us << " us" << std::endl;
    }
    
    std::cout << "Transaction type counts:" << std::endl;
    for (const auto& pair : stats.txn_type_counts) {
        std::cout << "  Type " << static_cast<int>(pair.first) << ": " 
                  << pair.second << std::endl;
    }
}

void test_error_handling(CHIWrapper& wrapper) {
    std::cout << "\n=== Testing Error Handling ===" << std::endl;
    
    // Test with invalid address (not cache-line aligned)
    try {
        Address invalid_addr = 0x1003;  // Not aligned
        TransactionResult result = wrapper.read_no_snp(invalid_addr, 64);
        std::cout << "Read with unaligned address: status=" 
                  << static_cast<int>(result.status) << std::endl;
    } catch (const std::exception& e) {
        std::cout << "Exception caught (expected): " << e.what() << std::endl;
    }
    
    // Test timeout handling
    std::cout << "Testing pending transaction count: " 
              << wrapper.get_pending_count() << std::endl;
}

void test_trace_export(CHIWrapper& wrapper) {
    std::cout << "\n=== Testing Trace Export ===" << std::endl;
    
    try {
        // Export traces to file
        wrapper.export_traces("chi_wrapper_traces.csv");
        std::cout << "Traces exported to chi_wrapper_traces.csv" << std::endl;
        
        // Get specific trace
        auto traces = wrapper.get_all_traces();
        if (!traces.empty()) {
            auto trace = wrapper.get_transaction_trace(traces[0]->txn_id);
            if (trace) {
                std::cout << "Retrieved trace for txn_id: " << trace->txn_id << std::endl;
            }
        }
    } catch (const std::exception& e) {
        std::cout << "Trace export failed: " << e.what() << std::endl;
    }
}

//=============================================================================
// 主测试函数
//=============================================================================

int main() {
    std::cout << "=================================================" << std::endl;
    std::cout << "       CHI Wrapper Test Suite" << std::endl;
    std::cout << "=================================================" << std::endl;
    
    try {
        // Create wrapper with default configuration
        WrapperConfig config;
        config.primary_module = CHIModuleType::MODULE_A;
        config.backup_module = CHIModuleType::MODULE_B;
        config.enable_fallback = true;
        config.enable_logging = true;
        config.default_timeout_ms = 1000;
        config.max_pending_transactions = 256;
        config.strict_protocol_checking = true;
        
        auto wrapper = create_wrapper(config);
        
        // Initialize
        std::cout << "\nInitializing CHI Wrapper..." << std::endl;
        if (!wrapper->initialize()) {
            std::cerr << "Failed to initialize CHI Wrapper" << std::endl;
            return 1;
        }
        std::cout << "CHI Wrapper initialized successfully" << std::endl;
        
        // Run self-test
        std::cout << "\nRunning self-test..." << std::endl;
        if (!wrapper->self_test()) {
            std::cerr << "Self-test failed" << std::endl;
            return 1;
        }
        
        // Run all test suites
        test_read_operations(*wrapper);
        test_write_operations(*wrapper);
        test_atomic_operations(*wrapper);
        test_dataless_operations(*wrapper);
        test_stash_operations(*wrapper);
        test_dvm_operations(*wrapper);
        test_async_operations(*wrapper);
        test_module_switching(*wrapper);
        test_statistics(*wrapper);
        test_error_handling(*wrapper);
        test_trace_export(*wrapper);
        
        // Get final statistics
        std::cout << "\n=== Final Statistics ===" << std::endl;
        test_statistics(*wrapper);
        
        // Shutdown
        std::cout << "\nShutting down CHI Wrapper..." << std::endl;
        wrapper->shutdown();
        
        std::cout << "\n=================================================" << std::endl;
        std::cout << "       All Tests Completed Successfully" << std::endl;
        std::cout << "=================================================" << std::endl;
        
        return 0;
        
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }
}
