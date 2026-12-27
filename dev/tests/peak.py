import resource, subprocess, sys, time, os
t=time.time()
r=subprocess.run(sys.argv[1:], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=dict(os.environ))
ru=resource.getrusage(resource.RUSAGE_CHILDREN)
print("rc=%d  pico de RAM=%d MB  tempo=%.0fs" % (r.returncode, ru.ru_maxrss/1024, time.time()-t))
