// 流量信息处理工具函数

function getDestInfo(dest) {
    var ip = dest.ip || dest.dest_ip;
    var dnsName = dest.hostname || null;
    
    if (dnsName) {
        var shortName = dnsName.replace(/^https?:\/\//, '').replace(/\/.*$/, '').replace(/^www\./, '');
        return { name: shortName, icon: '🔗', group: '网络', dnsName: dnsName };
    }
    
    return { name: ip, icon: '📍', group: '网络', dnsName: null };
}

/* ===== DNS日志解析（前端侧） ===== */

var DNSLOG_MONTHS = {'Jan':0,'Feb':1,'Mar':2,'Apr':3,'May':4,'Jun':5,'Jul':6,'Aug':7,'Sep':8,'Oct':9,'Nov':10,'Dec':11};

function parseDnsmasqLogFull(text, deviceIP) {
    var entries = [];
    var lines = text.split('\n');
    var now = new Date();
    var thisYear = now.getFullYear();
    
    for (var i = 0; i < lines.length; i++) {
        var line = lines[i].trim();
        if (!line) continue;
        
        var dnsIdx = line.indexOf('dnsmasq[');
        if (dnsIdx < 0) continue;
        
        var parts = line.split(/\s+/);
        if (parts.length < 4) continue;
        var mon = DNSLOG_MONTHS[parts[0]];
        if (mon === undefined) continue;
        var day = parseInt(parts[1], 10);
        var timeParts = parts[2].split(':');
        if (timeParts.length !== 3) continue;
        var hour = parseInt(timeParts[0], 10);
        var min = parseInt(timeParts[1], 10);
        var sec = parseInt(timeParts[2], 10);
        if (isNaN(day) || isNaN(hour) || isNaN(min) || isNaN(sec)) continue;
        var d = new Date(thisYear, mon, day, hour, min, sec);
        var ts = Math.floor(d.getTime() / 1000);
        
        var afterBracket = line.indexOf(']: ', dnsIdx);
        if (afterBracket < 0) continue;
        var msg = line.substring(afterBracket + 3);
        
        var clientIP = '';
        var fromMatch = msg.match(/ from (\d+\.\d+\.\d+\.\d+)/);
        if (fromMatch) {
            clientIP = fromMatch[1];
        } else {
            var ipPortMatch = msg.match(/(\d+\.\d+\.\d+\.\d+)\/\d+/);
            if (ipPortMatch) {
                clientIP = ipPortMatch[1];
            }
        }
        
        if (deviceIP && clientIP !== deviceIP) continue;
        
        var action = '';
        var domain = '';
        var target = '';
        
        if (msg.indexOf('query[') >= 0) {
            action = 'query';
            var qStart = msg.indexOf('] ') + 2;
            var fromIdx = msg.indexOf(' from ', qStart);
            if (fromIdx > 0) {
                domain = msg.substring(qStart, fromIdx).trim();
            }
        } else if (msg.indexOf('forwarded') >= 0) {
            action = 'forwarded';
            var fStart = msg.indexOf('forwarded ') + 10;
            var toIdx = msg.indexOf(' to ', fStart);
            if (toIdx > 0) {
                domain = msg.substring(fStart, toIdx).trim();
                target = msg.substring(toIdx + 4).trim();
            }
        } else if (msg.indexOf('reply ') >= 0) {
            action = 'reply';
            var rStart = msg.indexOf('reply ') + 6;
            var isIdx = msg.indexOf(' is ', rStart);
            if (isIdx > 0) {
                domain = msg.substring(rStart, isIdx).trim();
                target = msg.substring(isIdx + 4).trim();
            }
        } else if (msg.indexOf('cached ') >= 0) {
            action = 'cached';
            var cStart = msg.indexOf('cached ') + 7;
            var isIdx = msg.indexOf(' is ', cStart);
            if (isIdx > 0) {
                domain = msg.substring(cStart, isIdx).trim();
                target = msg.substring(isIdx + 4).trim();
            }
        }
        
        if (!domain) continue;
        if (domain.slice(-4) === '.lan') domain = domain.slice(0, -4);
        
        entries.push({
            ts: ts,
            client: clientIP,
            action: action,
            domain: domain,
            target: target
        });
    }
    
    entries.sort(function(a, b) { return b.ts - a.ts; });
    return entries;
}

var parseDnsmasqLog = parseDnsmasqLogFull;

/* ===== 数据聚合工具 ===== */

// 按IP地址聚合流量数据（同一个IP的不同端口记录合并）
function aggregateByIP(trafficList) {
    var aggregated = {};
    
    for (var i = 0; i < trafficList.length; i++) {
        var item = trafficList[i];
        var ip = item.ip || item.dest_ip || item.src_ip;
        
        if (!ip) continue;
        
        if (!aggregated[ip]) {
            // 新建快照项
            aggregated[ip] = {
                ip: ip,
                hostname: item.hostname || null,
                bytes_sent: 0,
                bytes_received: 0,
                packets_sent: 0,
                packets_received: 0,
                connections: 0,
                first_seen: item.time || Date.now(),
                last_seen: item.time || Date.now(),
                ports: new Set(),  // 记录涉及的端口
                protocols: new Set()  // 记录涉及的协议
            };
        }
        
        // 累加数据
        aggregated[ip].bytes_sent += item.bytes_sent || 0;
        aggregated[ip].bytes_received += item.bytes_received || 0;
        aggregated[ip].packets_sent += item.packets_sent || 0;
        aggregated[ip].packets_received += item.packets_received || 0;
        aggregated[ip].connections += 1;
        
        // 更新时间戳
        var itemTime = item.time || Date.now();
        if (itemTime < aggregated[ip].first_seen) {
            aggregated[ip].first_seen = itemTime;
        }
        if (itemTime > aggregated[ip].last_seen) {
            aggregated[ip].last_seen = itemTime;
        }
        
        // 记录端口和协议
        if (item.port || item.dest_port) {
            aggregated[ip].ports.add(item.port || item.dest_port);
        }
        if (item.proto || item.protocol) {
            aggregated[ip].protocols.add(item.proto || item.protocol);
        }
        
        // 更新hostname（优先使用已有值，无则更新）
        if (!aggregated[ip].hostname && item.hostname) {
            aggregated[ip].hostname = item.hostname;
        }
    }
    
    // 转换为数组并转换Set为数组
    return Object.values(aggregated).map(function(item) {
        return {
            ip: item.ip,
            hostname: item.hostname,
            bytes_sent: item.bytes_sent,
            bytes_received: item.bytes_received,
            packets_sent: item.packets_sent,
            packets_received: item.packets_received,
            connections: item.connections,
            first_seen: item.first_seen,
            last_seen: item.last_seen,
            total_bytes: item.bytes_sent + item.bytes_received,
            ports: Array.from(item.ports),
            protocols: Array.from(item.protocols)
        };
    }).sort(function(a, b) {
        // 按总流量降序排序
        return b.total_bytes - a.total_bytes;
    });
}

/* ===== IP反向解析（获取域名） ===== */

// IP反查域名缓存（避免重复查询）
var dnsCache = {};
var pendingRequests = {};

// 通过IP获取域名（使用浏览器原生DNS解析）
function resolveIPtoDomain(ip, callback) {
    // 检查缓存
    if (dnsCache[ip]) {
        callback(dnsCache[ip]);
        return;
    }
    
    // 检查是否有正在进行的请求
    if (pendingRequests[ip]) {
        pendingRequests[ip].push(callback);
        return;
    }
    
    // 标记正在请求
    pendingRequests[ip] = [callback];
    
    // 使用Web API进行DNS反向解析
    // 方法1: 使用getHostname（现代浏览器支持）
    if ('getHostname' in window) {
        window.getHostname(ip).then(function(hostname) {
            handleDNSResult(ip, hostname);
        }).catch(function() {
            handleDNSResult(ip, null);
        });
    } else {
        // 方法2: 使用RTCPeerConnection进行解析（兼容性更好）
        try {
            var pc = new RTCPeerConnection();
            pc.createDataChannel('');
            pc.createOffer().then(function(offer) {
                pc.setLocalDescription(offer);
                
                // 解析SDP中的候选地址获取域名
                var sdp = pc.localDescription.sdp;
                var lines = sdp.split('\r\n');
                var hostname = null;
                
                for (var i = 0; i < lines.length; i++) {
                    if (lines[i].startsWith('a=candidate:')) {
                        var parts = lines[i].split(' ');
                        var hostPart = parts[4];
                        // 如果不是IP地址格式，可能是域名
                        if (!/^\d+\.\d+\.\d+\.\d+$/.test(hostPart)) {
                            hostname = hostPart;
                            break;
                        }
                    }
                }
                
                pc.close();
                handleDNSResult(ip, hostname);
            }).catch(function() {
                pc.close();
                handleDNSResult(ip, null);
            });
        } catch (e) {
            // 方法3: 使用图片加载方式（备选方案）
            resolveWithImage(ip, callback);
        }
    }
}

// 使用图片加载方式进行DNS解析（备选方案）
function resolveWithImage(ip, callback) {
    var img = new Image();
    var startTime = Date.now();
    
    img.onload = function() {
        // 通常不会成功加载，但可以检查是否有缓存的域名
        dnsCache[ip] = null;
        callback(null);
    };
    
    img.onerror = function() {
        // 错误回调中无法直接获取域名，返回null
        dnsCache[ip] = null;
        callback(null);
    };
    
    // 设置超时
    setTimeout(function() {
        img.src = ''; // 停止加载
        if (!dnsCache[ip]) {
            dnsCache[ip] = null;
            callback(null);
        }
    }, 3000);
    
    // 尝试加载一个不存在的图片，触发DNS查询
    img.src = 'http://' + ip + '/favicon.ico?' + Date.now();
}

// 处理DNS解析结果
function handleDNSResult(ip, hostname) {
    dnsCache[ip] = hostname;
    
    // 通知所有等待的回调
    if (pendingRequests[ip]) {
        for (var i = 0; i < pendingRequests[ip].length; i++) {
            pendingRequests[ip][i](hostname);
        }
        delete pendingRequests[ip];
    }
}

// 批量解析IP地址
function batchResolveIPs(ipList, callback) {
    var results = {};
    var completed = 0;
    var total = ipList.length;
    
    if (total === 0) {
        callback(results);
        return;
    }
    
    for (var i = 0; i < ipList.length; i++) {
        var ip = ipList[i];
        resolveIPtoDomain(ip, function(hostname) {
            results[ip] = hostname;
            completed++;
            if (completed === total) {
                callback(results);
            }
        });
    }
}

function formatBytes(bytes) {
    if (!bytes || bytes === 0) return '0B';
    var units = ['B', 'KB', 'MB', 'GB'];
    var i = 0;
    var v = bytes;
    while (v >= 1024 && i < units.length - 1) { v /= 1024; i++; }
    return v.toFixed(i === 0 ? 0 : 1) + ' ' + units[i];
}

function formatTimeShort(ts) {
    var d = new Date(ts * 1000);
    var h = ('0' + d.getHours()).slice(-2);
    var m = ('0' + d.getMinutes()).slice(-2);
    return h + ':' + m;
}

function formatDateTime(ts) {
    var d = new Date(ts * 1000);
    var year = d.getFullYear();
    var month = ('0' + (d.getMonth() + 1)).slice(-2);
    var day = ('0' + d.getDate()).slice(-2);
    var h = ('0' + d.getHours()).slice(-2);
    var m = ('0' + d.getMinutes()).slice(-2);
    var s = ('0' + d.getSeconds()).slice(-2);
    return year + '-' + month + '-' + day + ' ' + h + ':' + m + ':' + s;
}