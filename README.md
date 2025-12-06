# 多租户Kerberos认证代理

## 概述

这是一个支持多租户的Kerberos认证代理库，允许在同一个程序中配置和使用多套独立的keytab和krb5.conf配置，实现租户间的完全隔离。

## 问题背景

标准的krb5库通过环境变量（如`KRB5_CONFIG`、`KRB5_KTNAME`）来配置keytab和krb5.conf文件。由于环境变量是全局的，在多租户场景下无法为每个租户使用不同的配置。

## 解决方案

本库通过以下方式实现多租户支持：

1. **独立的krb5上下文**：每个租户拥有独立的`krb5_context`，互不干扰
2. **显式keytab路径**：在API调用时直接指定keytab路径，而不是依赖环境变量
3. **自定义krb5.conf支持**：通过临时设置环境变量（在初始化前）来加载自定义配置文件
4. **线程安全**：使用读写锁和互斥锁保证多线程环境下的安全性

## 核心特性

- ✅ 支持多个租户同时运行
- ✅ 每个租户可配置独立的keytab文件
- ✅ 每个租户可配置独立的krb5.conf文件
- ✅ 线程安全设计
- ✅ 简单易用的API

## 编译

### 前置要求

- GCC编译器
- krb5开发库（通常通过`libkrb5-dev`或`krb5-devel`包安装）
- pthread库（通常已包含在系统中）

### 编译步骤

```bash
# 编译动态库、静态库和示例程序
make

# 仅编译动态库
make libmulti_tenant_krb5.so

# 仅编译静态库
make libmulti_tenant_krb5.a

# 清理编译产物
make clean
```

## 使用方法

### 基本使用

```c
#include "multi_tenant_krb5_proxy.h"

int main() {
    multi_tenant_krb5_manager_t manager;
    
    // 1. 初始化管理器
    multi_tenant_krb5_init(&manager);
    
    // 2. 添加租户配置
    multi_tenant_krb5_add_tenant(
        &manager,
        "tenant1",                          // 租户ID
        "/path/to/tenant1.keytab",         // keytab文件路径
        NULL,                               // krb5.conf路径（NULL使用默认）
        "service/hostname1@REALM1"         // 服务主体名称
    );
    
    // 3. 获取凭证
    krb5_creds *creds = NULL;
    multi_tenant_krb5_get_credentials(&manager, "tenant1", &creds);
    
    // 4. 使用凭证进行认证或其他操作
    // ...
    
    // 5. 清理资源
    krb5_free_cred_contents(ctx->krb5_ctx, creds);
    free(creds);
    multi_tenant_krb5_cleanup(&manager);
    
    return 0;
}
```

### 多租户示例

```c
// 添加多个租户
multi_tenant_krb5_add_tenant(&manager, "tenant1", 
    "/path/to/tenant1.keytab", NULL, "service1@REALM1");
    
multi_tenant_krb5_add_tenant(&manager, "tenant2", 
    "/path/to/tenant2.keytab", "/path/to/tenant2_krb5.conf", 
    "service2@REALM2");

// 为不同租户获取凭证
krb5_creds *creds1 = NULL;
krb5_creds *creds2 = NULL;

multi_tenant_krb5_get_credentials(&manager, "tenant1", &creds1);
multi_tenant_krb5_get_credentials(&manager, "tenant2", &creds2);

// 每个租户的凭证完全独立，互不干扰
```

### 自定义krb5.conf

```c
// 租户使用自定义krb5.conf
multi_tenant_krb5_add_tenant(
    &manager,
    "tenant1",
    "/path/to/tenant1.keytab",
    "/path/to/custom_krb5.conf",  // 自定义配置文件
    "service@REALM"
);
```

**注意**：自定义krb5.conf的实现依赖于在初始化前设置`KRB5_CONFIG`环境变量。在多线程环境下，如果多个线程同时初始化不同租户，可能会有竞争条件。建议：

1. **单线程初始化**：在程序启动时单线程初始化所有租户
2. **进程隔离**：为每个租户使用独立的进程
3. **线程本地存储**：使用线程本地存储来设置环境变量（需要额外实现）

## API参考

### 初始化与清理

#### `multi_tenant_krb5_init`
初始化多租户Kerberos管理器。

```c
int multi_tenant_krb5_init(multi_tenant_krb5_manager_t *manager);
```

**参数**：
- `manager`: 管理器指针

**返回值**：0成功，非0失败

#### `multi_tenant_krb5_cleanup`
清理管理器资源。

```c
void multi_tenant_krb5_cleanup(multi_tenant_krb5_manager_t *manager);
```

### 租户管理

#### `multi_tenant_krb5_add_tenant`
添加租户配置。

```c
int multi_tenant_krb5_add_tenant(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id,
    const char *keytab_path,
    const char *krb5_conf_path,
    const char *principal
);
```

**参数**：
- `manager`: 管理器指针
- `tenant_id`: 租户ID（唯一标识）
- `keytab_path`: keytab文件路径
- `krb5_conf_path`: krb5.conf文件路径（可为NULL）
- `principal`: 服务主体名称

**返回值**：0成功，非0失败

#### `multi_tenant_krb5_remove_tenant`
移除租户配置。

```c
int multi_tenant_krb5_remove_tenant(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id
);
```

### 认证操作

#### `multi_tenant_krb5_get_credentials`
获取租户的Kerberos凭证。

```c
int multi_tenant_krb5_get_credentials(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id,
    krb5_creds **creds
);
```

**返回值**：0成功，非0失败

**注意**：调用者负责释放返回的凭证：
```c
krb5_context ctx = multi_tenant_krb5_get_context(&manager, tenant_id);
krb5_free_cred_contents(ctx, creds);
free(creds);
```

#### `multi_tenant_krb5_authenticate`
使用租户配置进行Kerberos认证。

```c
int multi_tenant_krb5_authenticate(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id,
    const char *target_service
);
```

**参数**：
- `target_service`: 目标服务主体（可选，可为NULL）

#### `multi_tenant_krb5_get_context`
获取租户的krb5上下文（用于高级操作）。

```c
krb5_context multi_tenant_krb5_get_context(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id
);
```

## 线程安全

本库设计为线程安全：

- 使用`pthread_rwlock_t`保护租户列表的读写
- 每个租户上下文使用`pthread_mutex_t`保护其操作
- 多个线程可以同时为不同租户获取凭证

**注意**：自定义krb5.conf的加载依赖于环境变量，在多线程环境下可能存在竞争。建议在单线程环境下初始化所有租户。

## 限制与注意事项

1. **环境变量竞争**：自定义krb5.conf通过设置`KRB5_CONFIG`环境变量实现，在多线程环境下可能有竞争。建议在程序启动时单线程初始化所有租户。

2. **keytab路径**：keytab路径必须是绝对路径，且文件必须存在且可读。

3. **凭证缓存**：当前实现不自动管理凭证缓存，每次调用都会从keytab获取凭证。如需缓存，可以扩展实现。

4. **错误处理**：所有API调用都应检查返回值，错误信息通过`krb5_get_error_message`获取。

## 示例程序

编译并运行示例程序：

```bash
make example_multi_tenant
./example_multi_tenant
```

**注意**：示例程序中的keytab路径和主体名称需要替换为实际值。

## 高级用法

### 获取服务票据

```c
// 获取租户上下文
krb5_context ctx = multi_tenant_krb5_get_context(&manager, "tenant1");

// 解析目标服务主体
krb5_principal target_principal;
krb5_parse_name(ctx, "HTTP/server.example.com@REALM", &target_principal);

// 获取服务票据
krb5_creds *service_creds = NULL;
krb5_get_credentials(ctx, 0, ccache, service_creds, client_principal, target_principal);
```

### 多线程使用

```c
void *worker_thread(void *arg) {
    const char *tenant_id = (const char *)arg;
    
    krb5_creds *creds = NULL;
    int ret = multi_tenant_krb5_get_credentials(&manager, tenant_id, &creds);
    
    if (ret == 0) {
        // 使用凭证
        // ...
        
        // 清理
        krb5_context ctx = multi_tenant_krb5_get_context(&manager, tenant_id);
        krb5_free_cred_contents(ctx, creds);
        free(creds);
    }
    
    return NULL;
}
```

## 故障排查

### 常见错误

1. **"Failed to initialize krb5 context"**
   - 检查krb5库是否正确安装
   - 检查krb5.conf文件格式是否正确

2. **"Failed to resolve keytab"**
   - 检查keytab路径是否正确
   - 检查文件权限（需要可读）

3. **"Failed to get credentials from keytab"**
   - 检查keytab文件是否包含指定的主体
   - 检查主体名称格式是否正确（service/hostname@REALM）

### 调试建议

1. 启用详细日志：设置`KRB5_TRACE`环境变量
2. 验证keytab内容：使用`klist -kt /path/to/keytab`命令
3. 验证主体名称：使用`klist -kt /path/to/keytab | grep principal`

## 许可证

本代码示例仅供学习和参考使用。

## 贡献

欢迎提交问题和改进建议。
