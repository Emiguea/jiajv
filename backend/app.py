"""
智能家居安防系统 - Flask后端服务
功能: 接收传感器数据、存储事件日志、提供API接口
"""

from flask import Flask, request, jsonify, render_template
from flask_sqlalchemy import SQLAlchemy
from datetime import datetime
import os
import json

app = Flask(__name__)

# 配置数据库
basedir = os.path.abspath(os.path.dirname(__file__))
app.config['SQLALCHEMY_DATABASE_URI'] = 'sqlite:///' + os.path.join(basedir, '..', 'database', 'security_system.db')
app.config['SQLALCHEMY_TRACK_MODIFICATIONS'] = False
app.config['SECRET_KEY'] = 'smart-home-security-system-2024'

db = SQLAlchemy(app)

# 数据库模型
class SensorData(db.Model):
    """传感器数据表"""
    id = db.Column(db.Integer, primary_key=True)
    device_id = db.Column(db.String(50), nullable=False)
    sensor_type = db.Column(db.String(50), nullable=False)
    value = db.Column(db.Float, nullable=False)
    alarm_triggered = db.Column(db.Boolean, default=False)
    timestamp = db.Column(db.DateTime, default=datetime.utcnow)
    
    def to_dict(self):
        return {
            'id': self.id,
            'device_id': self.device_id,
            'sensor_type': self.sensor_type,
            'value': self.value,
            'alarm_triggered': self.alarm_triggered,
            'timestamp': self.timestamp.isoformat()
        }

class AlarmEvent(db.Model):
    """报警事件表"""
    id = db.Column(db.Integer, primary_key=True)
    device_id = db.Column(db.String(50), nullable=False)
    alarm_type = db.Column(db.String(50), nullable=False)
    message = db.Column(db.String(255), nullable=True)
    timestamp = db.Column(db.DateTime, default=datetime.utcnow)
    acknowledged = db.Column(db.Boolean, default=False)
    acknowledged_at = db.Column(db.DateTime, nullable=True)
    
    def to_dict(self):
        return {
            'id': self.id,
            'device_id': self.device_id,
            'alarm_type': self.alarm_type,
            'message': self.message,
            'timestamp': self.timestamp.isoformat(),
            'acknowledged': self.acknowledged,
            'acknowledged_at': self.acknowledged_at.isoformat() if self.acknowledged_at else None
        }

class DeviceStatus(db.Model):
    """设备状态表"""
    id = db.Column(db.Integer, primary_key=True)
    device_id = db.Column(db.String(50), unique=True, nullable=False)
    status = db.Column(db.Integer, default=0)
    alarm_active = db.Column(db.Boolean, default=False)
    last_heartbeat = db.Column(db.DateTime, default=datetime.utcnow)
    last_update = db.Column(db.DateTime, default=datetime.utcnow, onupdate=datetime.utcnow)
    
    def to_dict(self):
        return {
            'id': self.id,
            'device_id': self.device_id,
            'status': self.status,
            'alarm_active': self.alarm_active,
            'last_heartbeat': self.last_heartbeat.isoformat(),
            'last_update': self.last_update.isoformat()
        }

# API路由
@app.route('/')
def index():
    """首页 - 显示系统状态和报警记录"""
    return render_template('index.html')

@app.route('/api/heartbeat', methods=['POST'])
def heartbeat():
    """接收设备心跳"""
    try:
        data = request.get_json()
        
        device_id = data.get('device_id', 'unknown')
        status = data.get('status', 0)
        alarm = data.get('alarm', 0)
        
        # 查找或创建设备状态
        device = DeviceStatus.query.filter_by(device_id=device_id).first()
        if not device:
            device = DeviceStatus(device_id=device_id)
            db.session.add(device)
        
        device.status = status
        device.alarm_active = bool(alarm)
        device.last_heartbeat = datetime.utcnow()
        
        db.session.commit()
        
        return jsonify({
            'success': True,
            'message': 'Heartbeat received',
            'timestamp': datetime.utcnow().isoformat()
        }), 200
        
    except Exception as e:
        db.session.rollback()
        return jsonify({
            'success': False,
            'error': str(e)
        }), 500

@app.route('/api/sensor', methods=['POST'])
def sensor_data():
    """接收传感器数据"""
    try:
        data = request.get_json()
        
        device_id = data.get('device_id', 'unknown')
        sensor_type = data.get('sensor', 'unknown')
        value = data.get('value', 0)
        alarm_triggered = data.get('alarm_triggered', False)
        
        # 存储传感器数据
        sensor_record = SensorData(
            device_id=device_id,
            sensor_type=sensor_type,
            value=value,
            alarm_triggered=alarm_triggered
        )
        db.session.add(sensor_record)
        
        # 更新设备状态
        device = DeviceStatus.query.filter_by(device_id=device_id).first()
        if not device:
            device = DeviceStatus(device_id=device_id)
            db.session.add(device)
        device.last_update = datetime.utcnow()
        
        db.session.commit()
        
        return jsonify({
            'success': True,
            'message': 'Sensor data stored',
            'record_id': sensor_record.id
        }), 201
        
    except Exception as e:
        db.session.rollback()
        return jsonify({
            'success': False,
            'error': str(e)
        }), 500

@app.route('/api/alarm', methods=['POST'])
def alarm_event():
    """接收报警事件"""
    try:
        data = request.get_json()
        
        device_id = data.get('device_id', 'unknown')
        alarm_type = data.get('alarm_type', 'unknown')
        message = data.get('message', '')
        
        # 检查是否是重复报警（最近10秒内相同类型的报警）
        ten_seconds_ago = datetime.utcnow() - datetime.timedelta(seconds=10)
        existing_alarm = AlarmEvent.query.filter(
            AlarmEvent.device_id == device_id,
            AlarmEvent.alarm_type == alarm_type,
            AlarmEvent.timestamp >= ten_seconds_ago
        ).first()
        
        if existing_alarm:
            return jsonify({
                'success': True,
                'message': 'Duplicate alarm ignored',
                'duplicate': True
            }), 200
        
        # 创建新的报警事件
        alarm = AlarmEvent(
            device_id=device_id,
            alarm_type=alarm_type,
            message=message
        )
        db.session.add(alarm)
        
        # 更新设备状态
        device = DeviceStatus.query.filter_by(device_id=device_id).first()
        if not device:
            device = DeviceStatus(device_id=device_id)
            db.session.add(device)
        device.alarm_active = True
        device.last_update = datetime.utcnow()
        
        db.session.commit()
        
        return jsonify({
            'success': True,
            'message': 'Alarm event stored',
            'alarm_id': alarm.id
        }), 201
        
    except Exception as e:
        db.session.rollback()
        return jsonify({
            'success': False,
            'error': str(e)
        }), 500

@app.route('/api/alarms', methods=['GET'])
def get_alarms():
    """获取报警记录"""
    try:
        # 获取查询参数
        limit = request.args.get('limit', 100, type=int)
        offset = request.args.get('offset', 0, type=int)
        acknowledged = request.args.get('acknowledged', None)
        
        # 构建查询
        query = AlarmEvent.query
        
        if acknowledged is not None:
            query = query.filter_by(acknowledged=(acknowledged.lower() == 'true'))
        
        # 按时间倒序排列
        alarms = query.order_by(AlarmEvent.timestamp.desc()).offset(offset).limit(limit).all()
        total = query.count()
        
        return jsonify({
            'success': True,
            'total': total,
            'limit': limit,
            'offset': offset,
            'alarms': [alarm.to_dict() for alarm in alarms]
        }), 200
        
    except Exception as e:
        return jsonify({
            'success': False,
            'error': str(e)
        }), 500

@app.route('/api/sensors', methods=['GET'])
def get_sensor_data():
    """获取传感器历史数据"""
    try:
        # 获取查询参数
        limit = request.args.get('limit', 100, type=int)
        offset = request.args.get('offset', 0, type=int)
        sensor_type = request.args.get('type', None)
        hours = request.args.get('hours', None, type=int)
        
        # 构建查询
        query = SensorData.query
        
        if sensor_type:
            query = query.filter_by(sensor_type=sensor_type)
        
        if hours:
            time_threshold = datetime.utcnow() - datetime.timedelta(hours=hours)
            query = query.filter(SensorData.timestamp >= time_threshold)
        
        # 按时间倒序排列
        sensor_data = query.order_by(SensorData.timestamp.desc()).offset(offset).limit(limit).all()
        total = query.count()
        
        return jsonify({
            'success': True,
            'total': total,
            'limit': limit,
            'offset': offset,
            'sensor_data': [data.to_dict() for data in sensor_data]
        }), 200
        
    except Exception as e:
        return jsonify({
            'success': False,
            'error': str(e)
        }), 500

@app.route('/api/devices', methods=['GET'])
def get_devices():
    """获取设备状态"""
    try:
        devices = DeviceStatus.query.all()
        
        return jsonify({
            'success': True,
            'count': len(devices),
            'devices': [device.to_dict() for device in devices]
        }), 200
        
    except Exception as e:
        return jsonify({
            'success': False,
            'error': str(e)
        }), 500

@app.route('/api/alarms/<int:alarm_id>/acknowledge', methods=['POST'])
def acknowledge_alarm(alarm_id):
    """确认报警"""
    try:
        alarm = AlarmEvent.query.get(alarm_id)
        
        if not alarm:
            return jsonify({
                'success': False,
                'error': 'Alarm not found'
            }), 404
        
        alarm.acknowledged = True
        alarm.acknowledged_at = datetime.utcnow()
        
        # 检查是否还有其他未确认的同类型报警
        device = DeviceStatus.query.filter_by(device_id=alarm.device_id).first()
        if device:
            # 检查是否还有其他未确认的报警
            unacknowledged = AlarmEvent.query.filter_by(
                device_id=alarm.device_id,
                acknowledged=False
            ).count()
            if unacknowledged == 0:
                device.alarm_active = False
        
        db.session.commit()
        
        return jsonify({
            'success': True,
            'message': 'Alarm acknowledged',
            'alarm': alarm.to_dict()
        }), 200
        
    except Exception as e:
        db.session.rollback()
        return jsonify({
            'success': False,
            'error': str(e)
        }), 500

@app.route('/api/status', methods=['GET'])
def get_system_status():
    """获取系统整体状态"""
    try:
        # 获取设备状态
        devices = DeviceStatus.query.all()
        
        # 获取未确认的报警数量
        unacknowledged_alarms = AlarmEvent.query.filter_by(acknowledged=False).count()
        
        # 获取最近24小时的传感器数据统计
        time_threshold = datetime.utcnow() - datetime.timedelta(hours=24)
        
        hc_sr501_data = SensorData.query.filter(
            SensorData.sensor_type == 'HC-SR501',
            SensorData.timestamp >= time_threshold
        ).order_by(SensorData.timestamp.desc()).first()
        
        mq2_data = SensorData.query.filter(
            SensorData.sensor_type == 'MQ-2',
            SensorData.timestamp >= time_threshold
        ).order_by(SensorData.timestamp.desc()).first()
        
        # 检查是否有活跃的报警
        alarm_active = any(device.alarm_active for device in devices)
        
        return jsonify({
            'success': True,
            'system_status': {
                'alarm_active': alarm_active,
                'unacknowledged_alarms': unacknowledged_alarms,
                'device_count': len(devices)
            },
            'devices': [device.to_dict() for device in devices],
            'latest_sensor_data': {
                'HC-SR501': hc_sr501_data.to_dict() if hc_sr501_data else None,
                'MQ-2': mq2_data.to_dict() if mq2_data else None
            }
        }), 200
        
    except Exception as e:
        return jsonify({
            'success': False,
            'error': str(e)
        }), 500

# 初始化数据库
with app.app_context():
    # 确保数据库目录存在
    db_path = os.path.join(basedir, '..', 'database')
    os.makedirs(db_path, exist_ok=True)
    
    # 创建所有表
    db.create_all()
    print("数据库初始化完成")

if __name__ == '__main__':
    app.run(host='0.0.0.0', port=5000, debug=True)
