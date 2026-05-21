# 小米R3G 专用交叉编译器
CC = mipsel-openwrt-linux-gcc

# 源文件（完全匹配你的目录结构）
SRCS = src/main.c \
       src/thirdparty/mongoose/mongoose.c

SRCS += $(wildcard src/web/*.c)
SRCS += $(wildcard src/web/tool/*.c)
SRCS += $(wildcard src/web/API/*.c)
SRCS += $(wildcard src/info/*.c)
SRCS += $(wildcard data/user/*.c)
SRCS += $(wildcard tools/*.c)


# 目标可执行文件
TARGET = server_app

# 头文件路径
INCLUDES =  -I src \
            -I src/thirdparty/mongoose \
		    -I src/core \
		    -I inlcude \
		    -I src/web \
			-I src/web/tool \
			-I src/web/API \
			-I src/info \
			-I tools \
			-I data/user

			
# 核心修改：强制静态编译，解决依赖问题
CFLAGS = -Wall -O2 -static $(INCLUDES) -w

LDFLAGS = -static 
LDFLAGS += -T other/routes.lds

LIBS = -lpthread -lm





# 默认编译目标
all: $(TARGET)

# 编译链接规则
$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET) $(LDFLAGS) $(LIBS)

# 清理编译产物
clean:
	rm -f $(TARGET)

# 一键部署（强制二进制传输，避免文件损坏）
deploy: $(TARGET)
	scp  $(TARGET) root@192.168.1.1:/tmp
	scp  -r www root@192.168.1.1:/tmp
	
#P81gIdhj6IB1dgNsQdnTq6fuXK5jtk3PUGZhteJ4BII

# 运行提示
run:
	@echo "在小米R3G上执行："
	@echo "  cd /tmp"
	@echo "  chmod +x $(TARGET)"
	@echo "  ./$(TARGET)"