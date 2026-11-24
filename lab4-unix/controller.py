import redis

r = redis.Redis(host="broker", decode_responses=True)
N = 12

for i in range(N):
    r.lpush("tasks", i)

for _ in range(N):
    _, result = r.brpop("results")
    print(result)
