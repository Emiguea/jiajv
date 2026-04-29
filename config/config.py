"""
智能家居安防系统 - 配置文件
"""

# Flask服务配置
FLASK_HOST = '0.0.0.0'
FLASK_PORT = 5000
FLASK_DEBUG = True

# 数据库配置
DATABASE_PATH = '../database/security_system.db'

# 传感器阈值配置
SENSOR_THRESHOLDS = {
    'MQ2_SMOKE_THRESHOLD': 2000,      # MQ-2烟雾浓度报警阈值
    'HC_SR501_DEBOUNCE_MS': 500,       # HC-SR501人体检测防抖时间(ms)
}

# 通信配置
COMMUNICATION = {
    'ESP8266_BAUD_RATE': 115200,      # ESP8266与STM32通信波特率
    'HEARTBEAT_INTERVAL_MS': 10000,    # 心跳包发送间隔(ms)
    'ALARM_RETRY_COUNT': 3,            # 报警发送重试次数
}

# 报警配置
ALARM_CONFIG = {
    'ALARM_COOLDOWN_SECONDS': 10,      # 相同类型报警冷却时间
    'DEVICE_OFFLINE_THRESHOLD_SECONDS': 30,  # 设备离线判定时间
}
