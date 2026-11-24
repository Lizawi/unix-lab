import socket
import redis

r = redis.Redis(host="broker", decode_responses=True)
me = socket.gethostname()

def is_prime(n):
    return n > 1 and all(n % i for i in range(2, int(n ** 0.5) + 1))

while True:
    _, n = r.brpop("tasks")
    n = int(n)
    count = sum(is_prime(i) for i in range(n * 100000, (n + 1) * 100000))
    r.lpush("results", f"[{n}] простых: {count} (выполнил {me})")
