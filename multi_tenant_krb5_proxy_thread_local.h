#ifndef MULTI_TENANT_KRB5_PROXY_THREAD_LOCAL_H
#define MULTI_TENANT_KRB5_PROXY_THREAD_LOCAL_H

#include "multi_tenant_krb5_proxy.h"
#include <pthread.h>

/**
 * 线程本地存储版本的多租户Kerberos代理
 * 
 * 这个版本使用线程本地存储来避免环境变量竞争问题，
 * 更适合多线程环境下的自定义krb5.conf配置
 */

/**
 * 初始化线程本地存储（需要在程序启动时调用一次）
 * 
 * @return 0成功，非0失败
 */
int multi_tenant_krb5_thread_local_init(void);

/**
 * 清理线程本地存储
 */
void multi_tenant_krb5_thread_local_cleanup(void);

/**
 * 为当前线程设置krb5配置环境变量
 * 这个函数使用线程本地存储，不会影响其他线程
 * 
 * @param krb5_conf_path krb5.conf文件路径
 * @return 0成功，非0失败
 */
int multi_tenant_krb5_set_thread_local_config(const char *krb5_conf_path);

/**
 * 清除当前线程的krb5配置环境变量
 */
void multi_tenant_krb5_clear_thread_local_config(void);

/**
 * 添加租户配置（线程安全版本）
 * 使用线程本地存储来避免环境变量竞争
 * 
 * @param manager 管理器指针
 * @param tenant_id 租户ID
 * @param keytab_path keytab文件路径
 * @param krb5_conf_path krb5.conf文件路径（可为NULL）
 * @param principal 服务主体名称
 * @return 0成功，非0失败
 */
int multi_tenant_krb5_add_tenant_thread_safe(
    multi_tenant_krb5_manager_t *manager,
    const char *tenant_id,
    const char *keytab_path,
    const char *krb5_conf_path,
    const char *principal
);

#endif // MULTI_TENANT_KRB5_PROXY_THREAD_LOCAL_H
