CC = gcc
CFLAGS = -Wall -Wextra -g -fPIC
LDFLAGS = -lkrb5 -lpthread

# 目标文件
TARGET = libmulti_tenant_krb5.so
STATIC_TARGET = libmulti_tenant_krb5.a
THREAD_LOCAL_TARGET = libmulti_tenant_krb5_thread_local.so
THREAD_LOCAL_STATIC = libmulti_tenant_krb5_thread_local.a
EXAMPLE = example_multi_tenant

# 源文件
SOURCES = multi_tenant_krb5_proxy.c
OBJECTS = $(SOURCES:.c=.o)
THREAD_LOCAL_SOURCES = multi_tenant_krb5_proxy.c multi_tenant_krb5_proxy_thread_local.c
THREAD_LOCAL_OBJECTS = $(THREAD_LOCAL_SOURCES:.c=.o)
EXAMPLE_SOURCE = example_multi_tenant.c
EXAMPLE_OBJECT = $(EXAMPLE_SOURCE:.c=.o)

# 默认目标
all: $(TARGET) $(STATIC_TARGET) $(THREAD_LOCAL_TARGET) $(THREAD_LOCAL_STATIC) $(EXAMPLE)

# 动态库
$(TARGET): $(OBJECTS)
	$(CC) -shared -o $@ $^ $(LDFLAGS)

# 静态库
$(STATIC_TARGET): $(OBJECTS)
	ar rcs $@ $^

# 线程本地存储版本动态库
$(THREAD_LOCAL_TARGET): $(THREAD_LOCAL_OBJECTS)
	$(CC) -shared -o $@ $^ $(LDFLAGS)

# 线程本地存储版本静态库
$(THREAD_LOCAL_STATIC): $(THREAD_LOCAL_OBJECTS)
	ar rcs $@ $^

# 示例程序
$(EXAMPLE): $(EXAMPLE_OBJECT) $(STATIC_TARGET)
	$(CC) -o $@ $^ $(LDFLAGS)

# 编译目标文件
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# 清理
clean:
	rm -f $(OBJECTS) $(THREAD_LOCAL_OBJECTS) $(EXAMPLE_OBJECT) \
		$(TARGET) $(STATIC_TARGET) $(THREAD_LOCAL_TARGET) $(THREAD_LOCAL_STATIC) $(EXAMPLE)

# 安装（可选）
install: $(TARGET)
	cp $(TARGET) /usr/local/lib/
	cp multi_tenant_krb5_proxy.h /usr/local/include/
	ldconfig

.PHONY: all clean install
