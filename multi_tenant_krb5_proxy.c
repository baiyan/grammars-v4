#include "multi_tenant_krb5_proxy.h"
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>

#define INITIAL_CAPACITY 16

/**
 * 创建独立的krb5上下文，支持自定义配置文件
 * 
 * 注意：krb5库在初始化时会读取KRB5_CONFIG环境变量
 * 为了支持每个租户使用不同的krb5.conf，我们需要：
 * 1. 在初始化前设置环境变量（使用线程本地存储或进程隔离）
 * 2. 或者使用krb5的profile API手动加载配置
 * 
 * 这里我们采用方法1：在初始化前设置环境变量
 * 对于多线程环境，建议使用线程本地存储或进程隔离
 */
static int create_tenant_krb5_context(
    tenant_krb5_context_t *tenant_ctx,
    const char *krb5_conf_path
) {
    krb5_error_code ret;
    char *old_krb5_config = NULL;
    int env_set = 0;
    
    // 如果提供了自定义krb5.conf路径，先设置环境变量
    if (krb5_conf_path != NULL && strlen(krb5_conf_path) > 0) {
        // 检查文件是否存在
        struct stat st;
        if (stat(krb5_conf_path, &st) != 0) {
            fprintf(stderr, "Warning: krb5.conf file %s does not exist for tenant %s\n",
                    krb5_conf_path, tenant_ctx->tenant_id);
            // 继续使用默认配置
        } else {
            // 保存原始环境变量
            old_krb5_config = getenv("KRB5_CONFIG");
            if (old_krb5_config != NULL) {
                old_krb5_config = strdup(old_krb5_config);
            }
            
            // 设置新的环境变量
            // 注意：setenv在多线程环境下不是线程安全的
            // 对于生产环境，建议使用线程本地存储或进程隔离
            if (setenv("KRB5_CONFIG", krb5_conf_path, 1) == 0) {
                env_set = 1;
            } else {
                fprintf(stderr, "Warning: Failed to set KRB5_CONFIG for tenant %s\n",
                        tenant_ctx->tenant_id);
            }
        }
    }
    
    // 初始化krb5上下文（此时会读取KRB5_CONFIG环境变量）
    ret = krb5_init_context(&tenant_ctx->krb5_ctx);
    
    // 恢复原始环境变量
    if (env_set) {
        if (old_krb5_config != NULL) {
            setenv("KRB5_CONFIG", old_krb5_config, 1);
            free(old_krb5_config);
        } else {
            unsetenv("KRB5_CONFIG");
        }
    }
    
    if (ret != 0) {
        fprintf(stderr, "Failed to initialize krb5 context for tenant %s: %s\n",
                tenant_ctx->tenant_id, krb5_get_error_message(NULL, ret));
        return ret;
    }
    
    return 0;
}

/**
 * 初始化多租户Kerberos管理器
 */
int multi_tenant_krb5_init(multi_tenant_krb5_manager_t *manager) {
    if (manager == NULL) {
        return EINVAL;
    }
    
    memset(manager, 0, sizeof(multi_tenant_krb5_manager_t));
    
    manager->tenant_capacity = INITIAL_CAPACITY;
    manager->tenants = (tenant_krb5_context_t **)calloc(
        manager->tenant_capacity, 
        sizeof(tenant_krb5_context_t *)
    );
    
    if (manager->tenants == NULL) {
        return ENOMEM;
    }
    
    if (pthread_rwlock_init(&manager->rwlock, NULL) != 0) {
        free(manager->tenants);
        return errno;
    }
    
    return 0;
}

/**
 * 添加租户配置
 */
int multi_tenant_krb5_add_tenant(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id,
    const char *keytab_path,
    const char *krb5_conf_path,
    const char *principal
) {
    if (manager == NULL || tenant_id == NULL || 
        keytab_path == NULL || principal == NULL) {
        return EINVAL;
    }
    
    // 检查租户是否已存在
    pthread_rwlock_wrlock(&manager->rwlock);
    
    for (int i = 0; i < manager->tenant_count; i++) {
        if (manager->tenants[i] != NULL &&
            strcmp(manager->tenants[i]->tenant_id, tenant_id) == 0) {
            pthread_rwlock_unlock(&manager->rwlock);
            fprintf(stderr, "Tenant %s already exists\n", tenant_id);
            return EEXIST;
        }
    }
    
    // 扩展容量
    if (manager->tenant_count >= manager->tenant_capacity) {
        int new_capacity = manager->tenant_capacity * 2;
        tenant_krb5_context_t **new_tenants = (tenant_krb5_context_t **)realloc(
            manager->tenants,
            new_capacity * sizeof(tenant_krb5_context_t *)
        );
        if (new_tenants == NULL) {
            pthread_rwlock_unlock(&manager->rwlock);
            return ENOMEM;
        }
        manager->tenants = new_tenants;
        manager->tenant_capacity = new_capacity;
    }
    
    // 创建租户上下文
    tenant_krb5_context_t *tenant_ctx = 
        (tenant_krb5_context_t *)calloc(1, sizeof(tenant_krb5_context_t));
    if (tenant_ctx == NULL) {
        pthread_rwlock_unlock(&manager->rwlock);
        return ENOMEM;
    }
    
    tenant_ctx->tenant_id = strdup(tenant_id);
    tenant_ctx->keytab_path = strdup(keytab_path);
    tenant_ctx->principal = strdup(principal);
    
    if (krb5_conf_path != NULL) {
        tenant_ctx->krb5_conf_path = strdup(krb5_conf_path);
    }
    
    // 初始化互斥锁
    if (pthread_mutex_init(&tenant_ctx->mutex, NULL) != 0) {
        free(tenant_ctx->tenant_id);
        free(tenant_ctx->keytab_path);
        free(tenant_ctx->principal);
        if (tenant_ctx->krb5_conf_path) {
            free(tenant_ctx->krb5_conf_path);
        }
        free(tenant_ctx);
        pthread_rwlock_unlock(&manager->rwlock);
        return errno;
    }
    
    // 创建krb5上下文
    // 注意：如果使用自定义krb5.conf，需要在设置环境变量后初始化
    // 这里我们提供一个函数来处理这个逻辑
    int ret = create_tenant_krb5_context(tenant_ctx, krb5_conf_path);
    if (ret != 0) {
        pthread_mutex_destroy(&tenant_ctx->mutex);
        free(tenant_ctx->tenant_id);
        free(tenant_ctx->keytab_path);
        free(tenant_ctx->principal);
        if (tenant_ctx->krb5_conf_path) {
            free(tenant_ctx->krb5_conf_path);
        }
        free(tenant_ctx);
        pthread_rwlock_unlock(&manager->rwlock);
        return ret;
    }
    
    // 添加到管理器
    manager->tenants[manager->tenant_count++] = tenant_ctx;
    
    pthread_rwlock_unlock(&manager->rwlock);
    
    printf("Added tenant %s with keytab %s\n", tenant_id, keytab_path);
    return 0;
}

/**
 * 查找租户上下文
 */
static tenant_krb5_context_t *find_tenant_context(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id
) {
    for (int i = 0; i < manager->tenant_count; i++) {
        if (manager->tenants[i] != NULL &&
            strcmp(manager->tenants[i]->tenant_id, tenant_id) == 0) {
            return manager->tenants[i];
        }
    }
    return NULL;
}

/**
 * 获取租户的Kerberos凭证
 */
int multi_tenant_krb5_get_credentials(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id,
    krb5_creds **creds
) {
    if (manager == NULL || tenant_id == NULL || creds == NULL) {
        return EINVAL;
    }
    
    pthread_rwlock_rdlock(&manager->rwlock);
    tenant_krb5_context_t *tenant_ctx = find_tenant_context(manager, tenant_id);
    if (tenant_ctx == NULL) {
        pthread_rwlock_unlock(&manager->rwlock);
        return ENOENT;
    }
    
    // 锁定租户上下文（线程安全）
    pthread_mutex_lock(&tenant_ctx->mutex);
    pthread_rwlock_unlock(&manager->rwlock);
    
    krb5_error_code ret;
    krb5_principal principal = NULL;
    krb5_keytab keytab = NULL;
    krb5_get_init_creds_opt *options = NULL;
    
    // 解析主体名称
    ret = krb5_parse_name(tenant_ctx->krb5_ctx, tenant_ctx->principal, &principal);
    if (ret != 0) {
        fprintf(stderr, "Failed to parse principal %s: %s\n",
                tenant_ctx->principal, 
                krb5_get_error_message(tenant_ctx->krb5_ctx, ret));
        pthread_mutex_unlock(&tenant_ctx->mutex);
        return ret;
    }
    
    // 打开keytab文件
    ret = krb5_kt_resolve(tenant_ctx->krb5_ctx, tenant_ctx->keytab_path, &keytab);
    if (ret != 0) {
        fprintf(stderr, "Failed to resolve keytab %s: %s\n",
                tenant_ctx->keytab_path,
                krb5_get_error_message(tenant_ctx->krb5_ctx, ret));
        krb5_free_principal(tenant_ctx->krb5_ctx, principal);
        pthread_mutex_unlock(&tenant_ctx->mutex);
        return ret;
    }
    
    // 分配凭证结构
    *creds = (krb5_creds *)malloc(sizeof(krb5_creds));
    if (*creds == NULL) {
        krb5_kt_close(tenant_ctx->krb5_ctx, keytab);
        krb5_free_principal(tenant_ctx->krb5_ctx, principal);
        pthread_mutex_unlock(&tenant_ctx->mutex);
        return ENOMEM;
    }
    memset(*creds, 0, sizeof(krb5_creds));
    
    // 分配选项
    ret = krb5_get_init_creds_opt_alloc(tenant_ctx->krb5_ctx, &options);
    if (ret != 0) {
        free(*creds);
        krb5_kt_close(tenant_ctx->krb5_ctx, keytab);
        krb5_free_principal(tenant_ctx->krb5_ctx, principal);
        pthread_mutex_unlock(&tenant_ctx->mutex);
        return ret;
    }
    
    // 从keytab获取凭证
    ret = krb5_get_init_creds_keytab(
        tenant_ctx->krb5_ctx,
        *creds,
        principal,
        keytab,
        0,  // starttime (0 = now)
        NULL,  // in_tkt_service (optional)
        options
    );
    
    krb5_get_init_creds_opt_free(tenant_ctx->krb5_ctx, options);
    krb5_kt_close(tenant_ctx->krb5_ctx, keytab);
    krb5_free_principal(tenant_ctx->krb5_ctx, principal);
    pthread_mutex_unlock(&tenant_ctx->mutex);
    
    if (ret != 0) {
        fprintf(stderr, "Failed to get credentials from keytab: %s\n",
                krb5_get_error_message(tenant_ctx->krb5_ctx, ret));
        free(*creds);
        *creds = NULL;
        return ret;
    }
    
    return 0;
}

/**
 * 使用租户配置进行Kerberos认证
 */
int multi_tenant_krb5_authenticate(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id,
    const char *target_service
) {
    krb5_creds *creds = NULL;
    int ret = multi_tenant_krb5_get_credentials(manager, tenant_id, &creds);
    
    if (ret != 0) {
        return ret;
    }
    
    // 这里可以进一步处理凭证，比如验证、缓存等
    // 如果提供了target_service，可以进行服务票据获取
    
    pthread_rwlock_rdlock(&manager->rwlock);
    tenant_krb5_context_t *tenant_ctx = find_tenant_context(manager, tenant_id);
    if (tenant_ctx == NULL) {
        pthread_rwlock_unlock(&manager->rwlock);
        krb5_free_cred_contents(tenant_ctx->krb5_ctx, creds);
        free(creds);
        return ENOENT;
    }
    
    pthread_mutex_lock(&tenant_ctx->mutex);
    pthread_rwlock_unlock(&manager->rwlock);
    
    if (target_service != NULL) {
        // 获取服务票据
        krb5_principal target_principal = NULL;
        krb5_creds *service_creds = NULL;
        
        ret = krb5_parse_name(tenant_ctx->krb5_ctx, target_service, &target_principal);
        if (ret == 0) {
            service_creds = (krb5_creds *)malloc(sizeof(krb5_creds));
            if (service_creds != NULL) {
                ret = krb5_get_credentials(
                    tenant_ctx->krb5_ctx,
                    0,  // options
                    tenant_ctx->ccache,  // ccache (may be NULL)
                    service_creds,
                    creds->client,
                    target_principal
                );
                
                if (ret == 0) {
                    // 成功获取服务票据
                    krb5_free_cred_contents(tenant_ctx->krb5_ctx, service_creds);
                }
                free(service_creds);
            }
            krb5_free_principal(tenant_ctx->krb5_ctx, target_principal);
        }
    }
    
    pthread_mutex_unlock(&tenant_ctx->mutex);
    
    // 清理凭证
    krb5_free_cred_contents(tenant_ctx->krb5_ctx, creds);
    free(creds);
    
    return ret;
}

/**
 * 获取租户的krb5上下文
 */
krb5_context multi_tenant_krb5_get_context(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id
) {
    if (manager == NULL || tenant_id == NULL) {
        return NULL;
    }
    
    pthread_rwlock_rdlock(&manager->rwlock);
    tenant_krb5_context_t *tenant_ctx = find_tenant_context(manager, tenant_id);
    pthread_rwlock_unlock(&manager->rwlock);
    
    return tenant_ctx ? tenant_ctx->krb5_ctx : NULL;
}

/**
 * 移除租户配置
 */
int multi_tenant_krb5_remove_tenant(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id
) {
    if (manager == NULL || tenant_id == NULL) {
        return EINVAL;
    }
    
    pthread_rwlock_wrlock(&manager->rwlock);
    
    int found = 0;
    for (int i = 0; i < manager->tenant_count; i++) {
        if (manager->tenants[i] != NULL &&
            strcmp(manager->tenants[i]->tenant_id, tenant_id) == 0) {
            tenant_krb5_context_t *tenant_ctx = manager->tenants[i];
            
            // 清理krb5资源
            if (tenant_ctx->ccache) {
                krb5_cc_close(tenant_ctx->krb5_ctx, tenant_ctx->ccache);
            }
            krb5_free_context(tenant_ctx->krb5_ctx);
            
            // 清理其他资源
            pthread_mutex_destroy(&tenant_ctx->mutex);
            free(tenant_ctx->tenant_id);
            free(tenant_ctx->keytab_path);
            free(tenant_ctx->principal);
            if (tenant_ctx->krb5_conf_path) {
                free(tenant_ctx->krb5_conf_path);
            }
            free(tenant_ctx);
            
            // 从数组中移除
            manager->tenants[i] = NULL;
            // 压缩数组（可选）
            for (int j = i; j < manager->tenant_count - 1; j++) {
                manager->tenants[j] = manager->tenants[j + 1];
            }
            manager->tenant_count--;
            found = 1;
            break;
        }
    }
    
    pthread_rwlock_unlock(&manager->rwlock);
    
    return found ? 0 : ENOENT;
}

/**
 * 清理多租户Kerberos管理器
 */
void multi_tenant_krb5_cleanup(multi_tenant_krb5_manager_t *manager) {
    if (manager == NULL) {
        return;
    }
    
    pthread_rwlock_wrlock(&manager->rwlock);
    
    for (int i = 0; i < manager->tenant_count; i++) {
        if (manager->tenants[i] != NULL) {
            tenant_krb5_context_t *tenant_ctx = manager->tenants[i];
            
            if (tenant_ctx->ccache) {
                krb5_cc_close(tenant_ctx->krb5_ctx, tenant_ctx->ccache);
            }
            krb5_free_context(tenant_ctx->krb5_ctx);
            
            pthread_mutex_destroy(&tenant_ctx->mutex);
            free(tenant_ctx->tenant_id);
            free(tenant_ctx->keytab_path);
            free(tenant_ctx->principal);
            if (tenant_ctx->krb5_conf_path) {
                free(tenant_ctx->krb5_conf_path);
            }
            free(tenant_ctx);
        }
    }
    
    free(manager->tenants);
    manager->tenants = NULL;
    manager->tenant_count = 0;
    manager->tenant_capacity = 0;
    
    pthread_rwlock_unlock(&manager->rwlock);
    pthread_rwlock_destroy(&manager->rwlock);
}
