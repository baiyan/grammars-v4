# 多租户Kerberos认证解决方案

## 问题描述

在使用krb5库开发Kerberos认证代理程序时，遇到多租户场景下的配置隔离问题：

1. **环境变量的全局性**：krb5库通过环境变量（`KRB5_CONFIG`、`KRB5_KTNAME`）来配置keytab和krb5.conf文件
2. **无法隔离**：环境变量是进程级别的，无法为不同租户使用不同的配置
3. **多租户需求**：需要在同一个程序中同时支持多个租户，每个租户使用独立的keytab和krb5.conf

## 解决方案

### 方案1：独立的krb5上下文 + 显式keytab路径（推荐）

**核心思想**：
- 每个租户创建独立的`krb5_context`
- 在API调用时直接指定keytab路径，不依赖环境变量
- 使用线程锁保证线程安全

**优点**：
- ✅ 完全隔离，互不干扰
- ✅ 线程安全
- ✅ 实现简单，性能好

**缺点**：
- ⚠️ 自定义krb5.conf需要通过环境变量设置（在初始化前）

**实现要点**：

```c
// 1. 每个租户独立的上下文
typedef struct {
    char *tenant_id;
    krb5_context krb5_ctx;        // 独立的krb5上下文
    char *keytab_path;            // keytab文件路径
    char *krb5_conf_path;         // krb5.conf文件路径
    pthread_mutex_t mutex;        // 线程安全锁
} tenant_krb5_context_t;

// 2. 从keytab获取凭证时直接指定路径
krb5_kt_resolve(ctx, keytab_path, &keytab);
krb5_get_init_creds_keytab(ctx, creds, principal, keytab, ...);
```

### 方案2：进程隔离

**核心思想**：
- 为每个租户创建独立的子进程
- 每个进程设置自己的环境变量
- 通过IPC（管道、共享内存等）通信

**优点**：
- ✅ 完全隔离，最安全
- ✅ 环境变量设置无竞争

**缺点**：
- ❌ 进程开销大
- ❌ 通信复杂
- ❌ 不适合高并发场景

### 方案3：线程本地存储 + 环境变量

**核心思想**：
- 使用`pthread_key_t`实现线程本地存储
- 每个线程设置自己的`KRB5_CONFIG`环境变量
- 在初始化krb5上下文前设置

**优点**：
- ✅ 线程级别隔离
- ✅ 支持自定义krb5.conf

**缺点**：
- ⚠️ `setenv`在多线程环境下不是完全线程安全的
- ⚠️ 需要确保在初始化前设置环境变量

**实现要点**：

```c
// 线程本地存储
static pthread_key_t krb5_config_key;

// 设置线程本地配置
void set_thread_local_config(const char *krb5_conf_path) {
    char *value = strdup(krb5_conf_path);
    pthread_setspecific(krb5_config_key, value);
    setenv("KRB5_CONFIG", krb5_conf_path, 1);
}

// 在初始化前设置
set_thread_local_config("/path/to/custom_krb5.conf");
krb5_init_context(&ctx);
```

## 推荐实现

本仓库提供了**方案1**的完整实现，包含：

1. **核心库**：`multi_tenant_krb5_proxy.h/c`
   - 支持多租户管理
   - 线程安全设计
   - 显式keytab路径

2. **线程安全增强版**：`multi_tenant_krb5_proxy_thread_local.h/c`
   - 使用线程本地存储
   - 更好的自定义krb5.conf支持

3. **示例程序**：`example_multi_tenant.c`
   - 演示基本用法
   - 多租户示例

## 使用建议

### 场景1：仅使用不同的keytab，使用相同的krb5.conf

**推荐**：使用基础版本（`multi_tenant_krb5_proxy.h`）

```c
// 所有租户使用默认krb5.conf
multi_tenant_krb5_add_tenant(&manager, "tenant1", 
    "/path/to/tenant1.keytab", NULL, "service1@REALM1");
multi_tenant_krb5_add_tenant(&manager, "tenant2", 
    "/path/to/tenant2.keytab", NULL, "service2@REALM2");
```

### 场景2：需要不同的krb5.conf，单线程初始化

**推荐**：使用基础版本，在单线程环境下初始化

```c
// 在程序启动时，单线程初始化所有租户
multi_tenant_krb5_add_tenant(&manager, "tenant1", 
    "/path/to/tenant1.keytab", "/path/to/tenant1_krb5.conf", 
    "service1@REALM1");
```

### 场景3：需要不同的krb5.conf，多线程环境

**推荐**：使用线程本地存储版本

```c
// 初始化线程本地存储
multi_tenant_krb5_thread_local_init();

// 在多线程环境下添加租户
multi_tenant_krb5_add_tenant_thread_safe(&manager, "tenant1", 
    "/path/to/tenant1.keytab", "/path/to/tenant1_krb5.conf", 
    "service1@REALM1");
```

### 场景4：完全隔离，高安全性要求

**推荐**：使用进程隔离方案

```c
// 为每个租户fork子进程
pid_t pid = fork();
if (pid == 0) {
    // 子进程：设置环境变量，初始化krb5
    setenv("KRB5_CONFIG", "/path/to/tenant1_krb5.conf", 1);
    setenv("KRB5_KTNAME", "/path/to/tenant1.keytab", 1);
    // ... 处理租户1的请求
}
```

## 关键API对比

### 标准krb5库（单租户）

```c
// 依赖环境变量
setenv("KRB5_CONFIG", "/etc/krb5.conf", 1);
setenv("KRB5_KTNAME", "/etc/keytab", 1);

krb5_init_context(&ctx);
krb5_kt_default(ctx, &keytab);  // 使用默认keytab
krb5_get_init_creds_keytab(ctx, creds, principal, keytab, ...);
```

### 多租户版本

```c
// 不依赖环境变量，显式指定
multi_tenant_krb5_add_tenant(&manager, "tenant1", 
    "/path/to/tenant1.keytab", NULL, "service1@REALM1");

krb5_creds *creds = NULL;
multi_tenant_krb5_get_credentials(&manager, "tenant1", &creds);
// 内部使用显式keytab路径
krb5_kt_resolve(ctx, "/path/to/tenant1.keytab", &keytab);
krb5_get_init_creds_keytab(ctx, creds, principal, keytab, ...);
```

## 注意事项

1. **keytab路径**：必须使用绝对路径
2. **文件权限**：确保keytab文件可读
3. **主体名称格式**：`service/hostname@REALM`
4. **错误处理**：所有API调用都应检查返回值
5. **资源清理**：使用完毕后调用`multi_tenant_krb5_cleanup`

## 性能考虑

- **内存开销**：每个租户约占用几KB内存（主要是上下文结构）
- **初始化开销**：`krb5_init_context`开销较小，可接受
- **线程安全**：使用读写锁，读操作可并发，写操作互斥
- **凭证获取**：每次从keytab读取，如需缓存可扩展实现

## 总结

本解决方案通过为每个租户创建独立的krb5上下文和显式指定keytab路径，实现了多租户间的完全隔离。对于需要自定义krb5.conf的场景，提供了线程本地存储的增强版本。根据实际需求选择合适的方案即可。
