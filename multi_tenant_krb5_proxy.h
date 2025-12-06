#ifndef MULTI_TENANT_KRB5_PROXY_H
#define MULTI_TENANT_KRB5_PROXY_H

#include <krb5.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

/**
 * 租户Kerberos配置结构
 * 每个租户拥有独立的krb5上下文和配置
 */
typedef struct {
    char *tenant_id;              // 租户ID
    krb5_context krb5_ctx;        // 独立的krb5上下文
    char *keytab_path;            // keytab文件路径
    char *krb5_conf_path;         // krb5.conf文件路径（可选）
    char *principal;              // 服务主体名称
    krb5_ccache ccache;           // 凭证缓存（可选）
    pthread_mutex_t mutex;        // 线程安全锁
} tenant_krb5_context_t;

/**
 * 多租户Kerberos代理管理器
 */
typedef struct {
    tenant_krb5_context_t **tenants;  // 租户上下文数组
    int tenant_count;                 // 租户数量
    int tenant_capacity;              // 容量
    pthread_rwlock_t rwlock;          // 读写锁
} multi_tenant_krb5_manager_t;

/**
 * 初始化多租户Kerberos管理器
 * 
 * @param manager 管理器指针
 * @return 0成功，非0失败
 */
int multi_tenant_krb5_init(multi_tenant_krb5_manager_t *manager);

/**
 * 添加租户配置
 * 
 * @param manager 管理器指针
 * @param tenant_id 租户ID
 * @param keytab_path keytab文件路径
 * @param krb5_conf_path krb5.conf文件路径（可为NULL，使用默认配置）
 * @param principal 服务主体名称（格式：service/hostname@REALM）
 * @return 0成功，非0失败
 */
int multi_tenant_krb5_add_tenant(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id,
    const char *keytab_path,
    const char *krb5_conf_path,
    const char *principal
);

/**
 * 获取租户的Kerberos凭证
 * 
 * @param manager 管理器指针
 * @param tenant_id 租户ID
 * @param creds 输出的凭证指针
 * @return 0成功，非0失败
 */
int multi_tenant_krb5_get_credentials(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id,
    krb5_creds **creds
);

/**
 * 使用租户配置进行Kerberos认证
 * 
 * @param manager 管理器指针
 * @param tenant_id 租户ID
 * @param target_service 目标服务主体（可选）
 * @return 0成功，非0失败
 */
int multi_tenant_krb5_authenticate(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id,
    const char *target_service
);

/**
 * 获取租户的krb5上下文（用于高级操作）
 * 
 * @param manager 管理器指针
 * @param tenant_id 租户ID
 * @return krb5_context指针，失败返回NULL
 */
krb5_context multi_tenant_krb5_get_context(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id
);

/**
 * 移除租户配置
 * 
 * @param manager 管理器指针
 * @param tenant_id 租户ID
 * @return 0成功，非0失败
 */
int multi_tenant_krb5_remove_tenant(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id
);

/**
 * 清理多租户Kerberos管理器
 * 
 * @param manager 管理器指针
 */
void multi_tenant_krb5_cleanup(multi_tenant_krb5_manager_t *manager);

#endif // MULTI_TENANT_KRB5_PROXY_H
