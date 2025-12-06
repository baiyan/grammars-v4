# 快速开始指南

## 问题

如何在同一个程序中配置多套keytab/krb5.conf，支持多租户且互不干扰？

## 快速答案

使用本库提供的多租户Kerberos代理，每个租户拥有独立的krb5上下文和keytab配置。

## 5分钟上手

### 1. 包含头文件

```c
#include "multi_tenant_krb5_proxy.h"
```

### 2. 初始化管理器

```c
multi_tenant_krb5_manager_t manager;
multi_tenant_krb5_init(&manager);
```

### 3. 添加租户

```c
// 租户1：使用默认krb5.conf
multi_tenant_krb5_add_tenant(
    &manager,
    "tenant1",                          // 租户ID
    "/path/to/tenant1.keytab",        // keytab路径
    NULL,                               // 使用默认krb5.conf
    "service/hostname1@REALM1"         // 主体名称
);

// 租户2：使用自定义krb5.conf
multi_tenant_krb5_add_tenant(
    &manager,
    "tenant2",
    "/path/to/tenant2.keytab",
    "/path/to/tenant2_krb5.conf",     // 自定义配置文件
    "service/hostname2@REALM2"
);
```

### 4. 获取凭证

```c
krb5_creds *creds = NULL;
int ret = multi_tenant_krb5_get_credentials(&manager, "tenant1", &creds);

if (ret == 0) {
    // 使用凭证进行认证
    // ...
    
    // 清理凭证
    krb5_context ctx = multi_tenant_krb5_get_context(&manager, "tenant1");
    krb5_free_cred_contents(ctx, creds);
    free(creds);
}
```

### 5. 清理资源

```c
multi_tenant_krb5_cleanup(&manager);
```

## 完整示例

```c
#include "multi_tenant_krb5_proxy.h"
#include <stdio.h>

int main() {
    multi_tenant_krb5_manager_t manager;
    
    // 初始化
    if (multi_tenant_krb5_init(&manager) != 0) {
        fprintf(stderr, "初始化失败\n");
        return 1;
    }
    
    // 添加多个租户
    multi_tenant_krb5_add_tenant(&manager, "tenant1", 
        "/etc/security/keytabs/tenant1.keytab", NULL, 
        "HTTP/server1.example.com@EXAMPLE.COM");
    
    multi_tenant_krb5_add_tenant(&manager, "tenant2", 
        "/etc/security/keytabs/tenant2.keytab", 
        "/etc/krb5_tenant2.conf",
        "HTTP/server2.example.com@EXAMPLE2.COM");
    
    // 为不同租户获取凭证
    krb5_creds *creds1 = NULL, *creds2 = NULL;
    
    multi_tenant_krb5_get_credentials(&manager, "tenant1", &creds1);
    multi_tenant_krb5_get_credentials(&manager, "tenant2", &creds2);
    
    // 使用凭证...
    
    // 清理
    krb5_context ctx1 = multi_tenant_krb5_get_context(&manager, "tenant1");
    krb5_context ctx2 = multi_tenant_krb5_get_context(&manager, "tenant2");
    
    if (creds1) {
        krb5_free_cred_contents(ctx1, creds1);
        free(creds1);
    }
    if (creds2) {
        krb5_free_cred_contents(ctx2, creds2);
        free(creds2);
    }
    
    multi_tenant_krb5_cleanup(&manager);
    return 0;
}
```

## 关键点

1. **每个租户独立**：每个租户有独立的krb5上下文，互不干扰
2. **显式keytab路径**：不依赖环境变量，直接指定keytab路径
3. **线程安全**：支持多线程并发访问不同租户
4. **自定义配置**：支持为每个租户指定不同的krb5.conf

## 常见问题

### Q: 如何验证keytab文件？

```bash
klist -kt /path/to/keytab
```

### Q: 主体名称格式是什么？

格式：`service/hostname@REALM`

例如：`HTTP/www.example.com@EXAMPLE.COM`

### Q: 多线程环境下安全吗？

是的，库设计为线程安全。但建议在单线程环境下初始化所有租户。

### Q: 如何支持自定义krb5.conf？

在添加租户时指定`krb5_conf_path`参数即可。对于多线程环境，建议使用线程本地存储版本（`multi_tenant_krb5_proxy_thread_local.h`）。

## 下一步

- 查看 [README.md](README.md) 了解详细API文档
- 查看 [SOLUTION.md](SOLUTION.md) 了解实现原理
- 运行 `make example_multi_tenant` 编译示例程序
