/**
 * @file chi_common.h
 * @brief CHI协议通用定义和类型
 * @note 基于ARM CHI架构规范 (IHI 0050)
 * @version 1.0
 * @date 2025
 */

#ifndef CHI_COMMON_H
#define CHI_COMMON_H

#include <cstdint>
#include <string>
#include <memory>
#include <vector>
#include <functional>
#include <stdexcept>

namespace chi {

//=============================================================================
// 基础类型定义
//=============================================================================

using Address = uint64_t;
using TransactionID = uint32_t;
using NodeID = uint16_t;
using ByteEnable = uint8_t;
constexpr size_t CACHE_LINE_SIZE = 64;  // CHI标准缓存行大小

//=============================================================================
// 事务类型枚举
//=============================================================================
enum class TransactionType : uint8_t {
    // 读取事务
    READ_NO_SNP = 0x00,
    READ_ONCE = 0x01,
    READ_SHARED = 0x02,
    READ_UNIQUE = 0x03,
    READ_CLEAN = 0x04,
    READ_NOT_SHARED_DIRTY = 0x05,
    READ_PREFER_UNIQUE = 0x06,
    
    // 写入事务
    WRITE_NO_SNP_PTL = 0x08,
    WRITE_NO_SNP_FULL = 0x09,
    WRITE_UNIQUE = 0x0A,
    WRITE_BACK = 0x0B,
    COPY_BACK = 0x0C,
    
    // 原子事务
    ATOMIC_LOAD_ADD = 0x10,
    ATOMIC_LOAD_CLR = 0x11,
    ATOMIC_LOAD_EOR = 0x12,
    ATOMIC_LOAD_SET = 0x13,
    ATOMIC_LOAD_SWP = 0x14,
    ATOMIC_CAS = 0x15,
    
    // 数据less事务
    CLEAN_UNIQUE = 0x20,
    MAKE_UNIQUE = 0x21,
    EVICT = 0x22,
    CLEAN_SHARED = 0x23,
    CLEAN_INVALID = 0x24,
    
    // DVM事务
    DVM_OP = 0x30,
    
    // Stash事务
    STASH_ONCE_UNIQUE = 0x40,
    STASH_ONCE_SHARED = 0x41
};

//=============================================================================
// 缓存状态枚举
//=============================================================================
enum class CacheState : uint8_t {
    INVALID = 0x0,           // I - 无效
    UNIQUE_CLEAN = 0x1,      // UC - 独占干净
    UNIQUE_DIRTY = 0x2,      // UD - 独占脏
    SHARED = 0x3,            // S - 共享
    SHARED_CLEAN = 0x4,      // SC - 共享干净
    SHARED_DIRTY = 0x5,      // SD - 共享脏
    TRUNK = 0x6,             // T - MOESI trunk
    TIP = 0x7                // TIP - MOESI tip
};

//=============================================================================
// 响应状态枚举
//=============================================================================
enum class ResponseStatus : uint8_t {
    SUCCESS = 0x00,
    PARTIAL_SUCCESS = 0x01,
    RETRY = 0x02,
    FAILURE = 0x03,
    ERR_DECODE = 0x04,
    ERR_HINTS_DEC = 0x05,
    ERR_HINTS_ENC = 0x06,
    ERR_DEVICE = 0x07,
    ERR_ALIGN = 0x08,
    ERR_POISON = 0x09
};

//=============================================================================
// 内存属性
//=============================================================================
struct MemoryAttributes {
    bool is_snoopable = true;
    bool is_read_alloc = true;
    bool is_write_alloc = true;
    uint8_t cacheability = 0xF;  // 典型: 0xF = Normal Memory
    uint8_t allocation_hint = 0;
};

//=============================================================================
// 事务配置
//=============================================================================
struct TransactionConfig {
    TransactionType type;
    Address address;
    size_t size;              // 字节数
    TransactionID txn_id;
    NodeID src_id;             // 源节点ID
    NodeID tgt_id;             // 目标节点ID
    MemoryAttributes mem_attrs;
    bool early_write_ack = false;
    uint8_t qos = 0;          // QoS优先级 (0-15, 15最高)
    bool trace_enable = false;
};

//=============================================================================
// 事务结果
//=============================================================================
struct TransactionResult {
    ResponseStatus status;
    TransactionID txn_id;
    std::vector<uint8_t> data;
    CacheState cache_state;
    std::string error_message;
    
    bool is_success() const {
        return status == ResponseStatus::SUCCESS || 
               status == ResponseStatus::PARTIAL_SUCCESS;
    }
};

//=============================================================================
// 数据封包
//=============================================================================
struct DataPackage {
    Address address;
    std::vector<uint8_t> data;
    size_t size;
    CacheState state;
    bool is_poisoned = false;
    std::vector<bool> byte_poison_mask;  // 每字节的poison标记
};

//=============================================================================
// 回调函数类型
//=============================================================================
using CompletionCallback = std::function<void(const TransactionResult&)>;
using DataCallback = std::function<void(const DataPackage&)>;
using SnoopCallback = std::function<void(TransactionType, Address, CacheState)>;
using ErrorCallback = std::function<void(ResponseStatus, const std::string&)>;

//=============================================================================
// 配置结构
//=============================================================================
struct CHIConfig {
    NodeID node_id;
    size_t max_pending_transactions;
    size_t max_outstanding_reads;
    size_t max_outstanding_writes;
    bool enable_snoop;
    bool enable_atomics;
    bool enable_tracing;
    uint8_t default_qos;
};

//=============================================================================
// 异常类
//=============================================================================
class CHIException : public std::runtime_error {
public:
    CHIException(const std::string& msg, ResponseStatus status = ResponseStatus::FAILURE)
        : std::runtime_error(msg), status_(status) {}
    
    ResponseStatus get_status() const { return status_; }
    
private:
    ResponseStatus status_;
};

class CHITimeoutException : public CHIException {
public:
    CHITimeoutException(const std::string& msg)
        : CHIException(msg, ResponseStatus::FAILURE) {}
};

class CHIRetryException : public CHIException {
public:
    CHIRetryException(const std::string& msg)
        : CHIException(msg, ResponseStatus::RETRY) {}
};

} // namespace chi

#endif // CHI_COMMON_H
