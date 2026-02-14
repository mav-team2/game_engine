# Build & Deploy Guide

## 목차

1. [프로젝트 구조 요약](#1-프로젝트-구조-요약)
2. [사전 요구사항](#2-사전-요구사항)
3. [로컬 빌드 (WSL)](#3-로컬-빌드-wsl)
4. [로컬 테스트](#4-로컬-테스트)
5. [Docker 배포](#5-docker-배포)
6. [환경 변수](#6-환경-변수)
7. [트러블슈팅](#7-트러블슈팅)

---

## 1. 프로젝트 구조 요약

```
game_engine/
├── docker-compose.yml          # 전체 서비스 오케스트레이션
├── nginx/nginx.conf            # 리버스 프록시 설정
├── game_server/                # C++17 게임 서버 (핵심)
│   ├── CMakeLists.txt          # 빌드 설정 (FetchContent로 의존성 자동 다운로드)
│   ├── Dockerfile              # 멀티스테이지 Docker 빌드
│   └── src/
│       ├── main.cpp            # 진입점: uWS 앱, 게임 루프, WebSocket 핸들러
│       ├── core/               # 타입, 설정, 로거
│       ├── ecs/                # EnTT 컴포넌트 & 시스템
│       ├── game/               # World 상태, GameLoop (20Hz 고정 틱)
│       ├── net/                # MessagePack 프로토콜 직렬화
│       └── store/              # Redis 클라이언트 & Pub/Sub
├── web_server/                 # FastAPI (아직 미구현)
├── clients/                    # Phone + Wall 클라이언트 (아직 미구현)
└── docs/                       # 설계 문서
```

### 서비스 간 통신 흐름

```
                      :80
 사용자 폰 ──────► [Nginx] ──► /api/*    → FastAPI :8000
                      │
 미디어 월 ──────►     └──────► /ws/game  → Game Server :9001
                                               │
                                          [Redis :6379]
                                               │
                                          FastAPI :8000
```

---

## 2. 사전 요구사항

### 로컬 빌드 (WSL Ubuntu)

```bash
# 필수 패키지
sudo apt-get update
sudo apt-get install -y build-essential cmake git libssl-dev zlib1g-dev

# 확인
g++ --version    # 13.x 이상
cmake --version  # 4.2 이상
```

> **참고:** C++ 의존성(EnTT, nlohmann/json, uWebSockets, hiredis, redis-plus-plus)은
> CMake FetchContent로 빌드 시 자동 다운로드됩니다. 별도 설치 불필요.

### Docker 배포

```bash
docker --version          # 20.x 이상
docker compose version    # v2.x 이상
```

### 로컬 테스트 도구 (선택)

```bash
# Redis CLI (WSL)
sudo apt-get install -y redis-tools

# WebSocket 테스트 (Node.js)
npm install -g wscat

# 또는 Python
pip install websockets
```

---

## 3. 로컬 빌드 (WSL)

### 3.1 최초 빌드

```bash
# Windows에서 WSL 진입
wsl -d Ubuntu24

# 프로젝트 디렉토리 이동
cd /mnt/d/workspace/game_engine/game_server

# CMake 설정 (최초 1회 — 의존성 다운로드로 수 분 소요)
cmake -B build -DCMAKE_BUILD_TYPE=Release

# 컴파일
cmake --build build -j$(nproc) --parallel
```

빌드 결과: `build/game_server` (ELF 64-bit, ~1.1MB)

### 3.2 수정 후 재빌드 (증분 빌드)

```bash
# 소스 수정 후 빌드만 재실행 (cmake 설정은 불필요)
cmake --build build -j$(nproc)
```

### 3.3 클린 빌드

```bash
rm -rf build
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc) --parallel
```

### 3.4 Debug 빌드

```bash
cmake -B build-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug -j$(nproc)

# GDB 디버깅
gdb ./build-debug/game_server
```

---

## 4. 로컬 테스트

### 4.1 Redis 실행 (WSL)

게임 서버는 Redis가 필수입니다. Docker 또는 로컬 Redis를 먼저 시작하세요.

**방법 A: Docker로 Redis만 실행 (권장)**

```bash
# Windows PowerShell 또는 WSL
docker run -d --name redis-test -p 6379:6379 redis:7-alpine
```

**방법 B: WSL에 직접 설치**

```bash
sudo apt-get install -y redis-server
sudo service redis-server start
redis-cli ping   # PONG 응답 확인
```

### 4.2 게임 서버 실행

```bash
# WSL에서 실행
cd /mnt/d/workspace/game_engine/game_server

# 기본 설정으로 실행 (localhost:6379 Redis, 포트 9001)
./build/game_server

# 또는 환경변수로 설정 오버라이드
REDIS_URL=tcp://127.0.0.1:6379 \
PORT=9001 \
TICK_RATE=20 \
MAX_PLAYERS=100 \
./build/game_server
```

정상 시작 시 출력:

```
[HH:MM:SS.mmm] [INFO ] === Game Server v0.1.0 ===
[HH:MM:SS.mmm] [INFO ] Port: 9001 | Tick: 20Hz | Max players: 200
[HH:MM:SS.mmm] [INFO ] Connected to Redis: tcp://127.0.0.1:6379
[HH:MM:SS.mmm] [INFO ] GameLoop initialized: 20 ticks/sec
[HH:MM:SS.mmm] [INFO ] Redis subscriber listening on 2 channel(s)
[HH:MM:SS.mmm] [INFO ] Listening on port 9001
```

### 4.3 Health Check

```bash
curl http://localhost:9001/health
# 응답: {"players":0,"status":"ok","tick":42}
```

### 4.4 WebSocket 연결 테스트

게임 서버는 WebSocket 업그레이드 시 Redis `ws_token`으로 인증합니다.
로컬 테스트를 위해 수동으로 토큰을 생성합니다.

```bash
# 1. Redis에 테스트 토큰 + 아바타 데이터 수동 생성
redis-cli SET "ws_token:test123" "session_abc" EX 30
redis-cli HSET "avatar:session_abc" "display_name" "TestUser" "sprite_id" "1"

# 2. wscat으로 WebSocket 연결 (30초 내)
wscat -c "ws://localhost:9001/ws/game?token=test123" --binary

# 연결 성공 시 바이너리 snapshot 메시지가 수신됩니다.
```

**Python으로 테스트:**

```python
import asyncio, websockets, struct, json

async def test():
    # 먼저 redis-cli로 토큰 생성 필요
    uri = "ws://localhost:9001/ws/game?token=test123"
    async with websockets.connect(uri) as ws:
        # 초기 snapshot 수신
        data = await ws.recv()
        msg_type = data[0]
        print(f"Received msg type: 0x{msg_type:02x}")

        # Ping 전송 (MsgType 0x03)
        import msgpack
        payload = msgpack.packb({"ts": 1234567890})
        await ws.send(bytes([0x03]) + payload)

        # Pong 응답 수신
        pong = await ws.recv()
        print(f"Pong type: 0x{pong[0]:02x}")

asyncio.run(test())
```

### 4.5 Redis Pub/Sub로 플레이어 입퇴장 시뮬레이션

```bash
# 터미널 1: 게임 서버 실행 중

# 터미널 2: 플레이어 입장 이벤트 발행
redis-cli PUBLISH gs:player_join \
  '{"session_id":"npc_001","display_name":"Bot","sprite_id":2,"spawn_x":500,"spawn_y":300}'

# 게임 서버 로그 확인:
# [INFO ] Redis join event: npc_001
# [INFO ] Player entity created: npc_001

# 플레이어 퇴장
redis-cli PUBLISH gs:player_leave '{"session_id":"npc_001"}'

# health check로 player count 확인
curl -s http://localhost:9001/health | python3 -m json.tool
```

### 4.6 게임 서버 로그 모니터링

```bash
# ws:log 채널 구독 (게임 서버 → FastAPI 이벤트)
redis-cli SUBSCRIBE ws:log

# WebSocket 클라이언트가 연결/해제될 때 이벤트 수신:
# {"event":"player_left","player_count":0,"session_id":"session_abc"}
```

---

## 5. Docker 배포

### 5.1 게임 서버만 빌드

```bash
cd /path/to/game_engine

# 이미지 빌드
docker build -t game_server -f game_server/Dockerfile game_server/

# 단독 실행 (Redis가 별도로 실행 중이어야 함)
docker run --rm -it \
  -e REDIS_URL=tcp://host.docker.internal:6379 \
  -p 9001:9001 \
  game_server
```

### 5.2 전체 스택 배포 (docker compose)

```bash
cd /path/to/game_engine

# 전체 서비스 빌드 및 시작
docker compose up --build

# 백그라운드 실행
docker compose up --build -d

# 로그 확인
docker compose logs -f gameserver
docker compose logs -f redis

# 중지
docker compose down

# 볼륨 포함 완전 삭제
docker compose down -v
```

### 5.3 현재 docker-compose.yml 서비스 구성

| 서비스         | 이미지                   | 포트         | 설명                          |
| -------------- | ------------------------ | ------------ | ----------------------------- |
| **nginx**      | `nginx:alpine`           | `:80` → 외부 | 리버스 프록시, 정적 파일 서빙 |
| **redis**      | `redis:7-alpine`         | 내부 전용    | 캐시 + Pub/Sub                |
| **fastapi**    | `web_server/Dockerfile`  | 내부 `:8000` | REST API (미구현)             |
| **gameserver** | `game_server/Dockerfile` | 내부 `:9001` | C++ 게임 엔진                 |

### 5.4 프로덕션 배포 시 주의사항

```bash
# .env 파일에 시크릿 관리
echo "SECRET_KEY=$(openssl rand -hex 32)" > .env

# docker-compose.yml의 SECRET_KEY 참조:
# SECRET_KEY=${SECRET_KEY:-dev-secret-change-me}
```

| 항목           | 개발 환경              | 프로덕션                |
| -------------- | ---------------------- | ----------------------- |
| `REDIS_URL`    | `tcp://redis:6379`     | 동일 (내부 네트워크)    |
| `SECRET_KEY`   | `dev-secret-change-me` | `.env`에서 랜덤 생성    |
| `MAX_PLAYERS`  | 200                    | 서버 스펙에 맞게 조정   |
| `TICK_RATE`    | 20                     | 20 (변경 불필요)        |
| Nginx HTTPS    | 미설정                 | TLS 인증서 추가 필요    |
| Redis 비밀번호 | 없음                   | `requirepass` 설정 필요 |

---

## 6. 환경 변수

### Game Server (C++)

| 변수                 | 기본값                 | 설명                  |
| -------------------- | ---------------------- | --------------------- |
| `REDIS_URL`          | `tcp://127.0.0.1:6379` | Redis 접속 URI        |
| `PORT`               | `9001`                 | WebSocket 리스닝 포트 |
| `TICK_RATE`          | `20`                   | 초당 게임 틱 수 (Hz)  |
| `MAX_PLAYERS`        | `200`                  | 최대 동시 접속 수     |
| `MAP_WIDTH`          | `2000`                 | 맵 가로 크기 (px)     |
| `MAP_HEIGHT`         | `1500`                 | 맵 세로 크기 (px)     |
| `PLAYER_SPEED`       | `200`                  | 이동 속도 (px/sec)    |
| `INTERACTION_RADIUS` | `80`                   | 상호작용 범위 (px)    |

### FastAPI (Python, 미구현)

| 변수          | 기본값                 | 설명                           |
| ------------- | ---------------------- | ------------------------------ |
| `REDIS_URL`   | `redis://redis:6379`   | Redis 접속 URI (redis-py 형식) |
| `GAME_WS_URL` | `ws://gameserver:9001` | 게임 서버 WebSocket URL        |
| `SECRET_KEY`  | `dev-secret-change-me` | 세션 서명 키                   |

---

## 7. 트러블슈팅

### Redis 연결 실패

```
[ERROR] Redis connection failed: failed to connect to Redis (127.0.0.1:6379)
```

| 원인                   | 해결                                             |
| ---------------------- | ------------------------------------------------ |
| Redis 미실행           | `docker run -d -p 6379:6379 redis:7-alpine`      |
| Docker 네트워크 불일치 | `REDIS_URL=tcp://host.docker.internal:6379` 사용 |
| WSL↔Windows 포트       | WSL에서 `redis-cli ping`으로 확인                |

### 포트 바인딩 실패

```
[ERROR] Failed to listen on port 9001
```

| 원인         | 해결                                                 |
| ------------ | ---------------------------------------------------- |
| 포트 사용 중 | `lsof -i :9001` 또는 `PORT=9002 ./build/game_server` |
| 권한 부족    | 1024 이상 포트 사용 (기본값 9001은 OK)               |

### CMake FetchContent 다운로드 실패

```
CMake Error ... Failed to download ...
```

| 원인            | 해결                                 |
| --------------- | ------------------------------------ |
| 네트워크/프록시 | `git config --global http.proxy ...` |
| 특정 태그 없음  | `CMakeLists.txt`에서 `GIT_TAG` 확인  |
| 클린 재빌드     | `rm -rf build && cmake -B build`     |

### WSL에서 빌드 느림 (Windows 드라이브)

`/mnt/d/` 경로는 Windows 파일시스템 위이므로 I/O가 느립니다.

```bash
# 빠른 빌드를 원하면 WSL 네이티브 경로로 복사
cp -r /mnt/d/workspace/game_engine ~/game_engine
cd ~/game_engine/game_server
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j$(nproc)
```

### Generic Lambda에서 template 키워드 누락

```
error: expected primary-expression before '>' token
  val.get<std::string>()
```

uWebSockets 핸들러는 `auto*` 파라미터를 사용하므로, 내부에서 nlohmann::json의
템플릿 메서드 호출 시 `template` 키워드가 필요합니다:

```cpp
// 오류
val.get<std::string>()

// 수정
val.template get<std::string>()
```
