#include "multi_tenant_krb5_proxy.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/**
 * 示例程序：演示如何使用多租户Kerberos认证代理
 */
int main(int argc, char *argv[]) {
    multi_tenant_krb5_manager_t manager;
    int ret;
    
    printf("=== 多租户Kerberos认证代理示例程序 ===\n\n");
    
    // 初始化管理器
    ret = multi_tenant_krb5_init(&manager);
    if (ret != 0) {
        fprintf(stderr, "Failed to initialize manager: %d\n", ret);
        return 1;
    }
    
    // 示例1：添加租户1（使用默认krb5.conf）
    printf("添加租户1...\n");
    ret = multi_tenant_krb5_add_tenant(
        &manager,
        "tenant1",
        "/path/to/tenant1.keytab",  // 替换为实际的keytab路径
        NULL,  // 使用默认krb5.conf
        "service/hostname1@REALM1"  // 替换为实际的主体名称
    );
    if (ret != 0) {
        fprintf(stderr, "Failed to add tenant1: %d\n", ret);
    } else {
        printf("租户1添加成功\n");
    }
    
    // 示例2：添加租户2（使用自定义krb5.conf）
    printf("\n添加租户2...\n");
    ret = multi_tenant_krb5_add_tenant(
        &manager,
        "tenant2",
        "/path/to/tenant2.keytab",  // 替换为实际的keytab路径
        "/path/to/tenant2_krb5.conf",  // 自定义krb5.conf路径
        "service/hostname2@REALM2"  // 替换为实际的主体名称
    );
    if (ret != 0) {
        fprintf(stderr, "Failed to add tenant2: %d\n", ret);
    } else {
        printf("租户2添加成功\n");
    }
    
    // 示例3：为租户1获取凭证
    printf("\n为租户1获取Kerberos凭证...\n");
    krb5_creds *creds1 = NULL;
    ret = multi_tenant_krb5_get_credentials(&manager, "tenant1", &creds1);
    if (ret != 0) {
        fprintf(stderr, "Failed to get credentials for tenant1: %d\n", ret);
    } else {
        printf("租户1凭证获取成功\n");
        // 使用凭证...
        // 注意：实际使用时需要清理凭证
        tenant_krb5_context_t *ctx = NULL;
        pthread_rwlock_rdlock(&manager.rwlock);
        for (int i = 0; i < manager.tenant_count; i++) {
            if (manager.tenants[i] != NULL &&
                strcmp(manager.tenants[i]->tenant_id, "tenant1") == 0) {
                ctx = manager.tenants[i];
                break;
            }
        }
        pthread_rwlock_unlock(&manager.rwlock);
        if (ctx) {
            krb5_free_cred_contents(ctx->krb5_ctx, creds1);
        }
        free(creds1);
    }
    
    // 示例4：为租户2进行认证
    printf("\n为租户2进行Kerberos认证...\n");
    ret = multi_tenant_krb5_authenticate(&manager, "tenant2", NULL);
    if (ret != 0) {
        fprintf(stderr, "Failed to authenticate tenant2: %d\n", ret);
    } else {
        printf("租户2认证成功\n");
    }
    
    // 示例5：获取租户的krb5上下文（用于高级操作）
    printf("\n获取租户1的krb5上下文...\n");
    krb5_context krb5_ctx = multi_tenant_krb5_get_context(&manager, "tenant1");
    if (krb5_ctx == NULL) {
        fprintf(stderr, "Failed to get context for tenant1\n");
    } else {
        printf("成功获取租户1的krb5上下文\n");
        // 可以使用krb5_ctx进行其他操作
    }
    
    // 示例6：移除租户
    printf("\n移除租户1...\n");
    ret = multi_tenant_krb5_remove_tenant(&manager, "tenant1");
    if (ret != 0) {
        fprintf(stderr, "Failed to remove tenant1: %d\n", ret);
    } else {
        printf("租户1移除成功\n");
    }
    
    // 清理资源
    printf("\n清理资源...\n");
    multi_tenant_krb5_cleanup(&manager);
    printf("清理完成\n");
    
    return 0;
}

/**
 * 多线程示例：演示在多线程环境下使用多租户Kerberos代理
 */
void *tenant_worker(void *arg) {
    const char *tenant_id = (const char *)arg;
    multi_tenant_krb5_manager_t *manager = NULL;  // 应该从外部传入
    
    printf("线程 %lu: 为租户 %s 获取凭证\n", 
           (unsigned long)pthread_self(), tenant_id);
    
    krb5_creds *creds = NULL;
    int ret = multi_tenant_krb5_get_credentials(manager, tenant_id, &creds);
    
    if (ret == 0) {
        printf("线程 %lu: 租户 %s 凭证获取成功\n",
               (unsigned long)pthread_self(), tenant_id);
        
        // 使用凭证...
        
        // 清理
        tenant_krb5_context_t *ctx = NULL;
        pthread_rwlock_rdlock(&manager->rwlock);
        for (int i = 0; i < manager->tenant_count; i++) {
            if (manager->tenants[i] != NULL &&
                strcmp(manager->tenants[i]->tenant_id, tenant_id) == 0) {
                ctx = manager->tenants[i];
                break;
            }
        }
        pthread_rwlock_unlock(&manager->rwlock);
        if (ctx) {
            krb5_free_cred_contents(ctx->krb5_ctx, creds);
        }
        free(creds);
    } else {
        fprintf(stderr, "线程 %lu: 租户 %s 凭证获取失败: %d\n",
                (unsigned long)pthread_self(), tenant_id, ret);
    }
    
    return NULL;
}
