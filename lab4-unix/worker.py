import signal
import socket
import redis

r = redis.Redis(host="broker", decode_responses=True)
me = socket.gethostname()
mine = f"processing:{me}"

running = True

def stop(signum, frame):
    global running
    print(f"{me}: получен сигнал {signal.Signals(signum).name}, завершаюсь после текущей задачи")
    running = False

signal.signal(signal.SIGTERM, stop)
signal.signal(signal.SIGINT, stop)

def is_prime(n):
    return n > 1 and all(n % i for i in range(2, int(n ** 0.5) + 1))

while True:
    task = r.lmove(mine, "tasks", "LEFT", "RIGHT")
    if task is None:
        break

while running:
    task = r.blmove("tasks", mine, 1, "RIGHT", "LEFT")
    if task is None:
        continue
    n = int(task)
    count = sum(is_prime(i) for i in range(n * 100000, (n + 1) * 100000))

    with r.pipeline() as p:
        p.lpush("results", f"[{n}] простых: {count} (выполнил {me})")
        p.lrem(mine, 1, task)
        p.execute()

print(f"{me}: остановлен")
