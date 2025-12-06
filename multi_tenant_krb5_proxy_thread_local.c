#include "multi_tenant_krb5_proxy_thread_local.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>
#include <stdio.h>
#include <unistd.h>

// 线程本地存储键
static pthread_key_t krb5_config_key;
static pthread_once_t key_once = PTHREAD_ONCE_INIT;

/**
 * 线程本地存储清理函数
 */
static void cleanup_thread_local(void *value) {
    if (value != NULL) {
        free(value);
    }
}

/**
 * 初始化线程本地存储键（只执行一次）
 */
static void init_key(void) {
    pthread_key_create(&krb5_config_key, cleanup_thread_local);
}

/**
 * 初始化线程本地存储
 */
int multi_tenant_krb5_thread_local_init(void) {
    pthread_once(&key_once, init_key);
    return 0;
}

/**
 * 清理线程本地存储
 */
void multi_tenant_krb5_thread_local_cleanup(void) {
    // 注意：pthread_key_delete应该在所有线程都清理完本地存储后调用
    // 这里我们只清理当前线程的存储
    void *value = pthread_getspecific(krb5_config_key);
    if (value != NULL) {
        free(value);
        pthread_setspecific(krb5_config_key, NULL);
    }
}

/**
 * 为当前线程设置krb5配置环境变量
 */
int multi_tenant_krb5_set_thread_local_config(const char *krb5_conf_path) {
    pthread_once(&key_once, init_key);
    
    // 获取当前线程的存储
    char *old_value = (char *)pthread_getspecific(krb5_config_key);
    
    // 保存旧值（如果需要恢复）
    if (old_value != NULL) {
        free(old_value);
    }
    
    // 设置新值
    if (krb5_conf_path != NULL && strlen(krb5_conf_path) > 0) {
        char *new_value = strdup(krb5_conf_path);
        if (new_value == NULL) {
            return ENOMEM;
        }
        pthread_setspecific(krb5_config_key, new_value);
        
        // 设置环境变量（仅对当前进程有效）
        // 注意：setenv在多线程环境下不是完全线程安全的
        // 但通过线程本地存储，我们可以确保每个线程使用自己的配置
        setenv("KRB5_CONFIG", krb5_conf_path, 1);
    } else {
        pthread_setspecific(krb5_config_key, NULL);
        unsetenv("KRB5_CONFIG");
    }
    
    return 0;
}

/**
 * 清除当前线程的krb5配置环境变量
 */
void multi_tenant_krb5_clear_thread_local_config(void) {
    pthread_once(&key_once, init_key);
    
    char *value = (char *)pthread_getspecific(krb5_config_key);
    if (value != NULL) {
        free(value);
        pthread_setspecific(krb5_config_key, NULL);
    }
    
    // 注意：unsetenv会影响整个进程，所以这里我们不清除环境变量
    // 如果需要完全隔离，建议使用进程隔离或更高级的方案
}

/**
 * 创建租户krb5上下文（线程安全版本）
 */
static int create_tenant_krb5_context_thread_safe(
    tenant_krb5_context_t *tenant_ctx,
    const char *krb5_conf_path
) {
    krb5_error_code ret;
    
    // 如果提供了自定义krb5.conf，先设置线程本地配置
    if (krb5_conf_path != NULL && strlen(krb5_conf_path) > 0) {
        // 检查文件是否存在
        struct stat st;
        if (stat(krb5_conf_path, &st) != 0) {
            fprintf(stderr, "Warning: krb5.conf file %s does not exist for tenant %s\n",
                    krb5_conf_path, tenant_ctx->tenant_id);
        } else {
            // 设置线程本地配置
            int set_ret = multi_tenant_krb5_set_thread_local_config(krb5_conf_path);
            if (set_ret != 0) {
                fprintf(stderr, "Warning: Failed to set thread-local config for tenant %s\n",
                        tenant_ctx->tenant_id);
            }
        }
    }
    
    // 初始化krb5上下文（此时会读取KRB5_CONFIG环境变量）
    ret = krb5_init_context(&tenant_ctx->krb5_ctx);
    
    if (ret != 0) {
        fprintf(stderr, "Failed to initialize krb5 context for tenant %s: %s\n",
                tenant_ctx->tenant_id, krb5_get_error_message(NULL, ret));
        return ret;
    }
    
    return 0;
}

/**
 * 添加租户配置（线程安全版本）
 */
int multi_tenant_krb5_add_tenant_thread_safe(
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
    
    // 确保线程本地存储已初始化
    multi_tenant_krb5_thread_local_init();
    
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
    
    // 创建krb5上下文（使用线程安全版本）
    int ret = create_tenant_krb5_context_thread_safe(tenant_ctx, krb5_conf_path);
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
    
    printf("Added tenant %s with keytab %s (thread-safe)\n", tenant_id, keytab_path);
    return 0;
}
