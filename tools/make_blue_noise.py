"""固定种子 64x64 周期 void-and-cluster 排序（仅离线生成）。"""
import numpy as np, base64
N=64; M=N*N
rng=np.random.default_rng(20261130)
y,x=np.ogrid[:N,:N];d=np.minimum(x,N-x)**2+np.minimum(y,N-y)**2
kernel=np.exp(-d/(2*1.5**2));indices=np.arange(M);points=np.zeros(M,dtype=bool);points[rng.choice(M,M//2,replace=False)]=True
field=np.fft.ifft2(np.fft.fft2(points.reshape(N,N))*np.fft.fft2(kernel)).real

def update(field,i,sign):
    field+=sign*np.roll(np.roll(kernel,i//N,axis=0),i%N,axis=1)
for _ in range(M*4):
    cluster=np.argmax(np.where(points,field.ravel(),-np.inf));points[cluster]=False;update(field,cluster,-1)
    void=np.argmin(np.where(~points,field.ravel(),np.inf));points[void]=True;update(field,void,1)
    if cluster==void:break
seed=points.copy();base=field.copy();rank=np.zeros(M,dtype='<u2')
for k in range(M//2-1,-1,-1):
    i=np.argmax(np.where(points,field.ravel(),-np.inf));rank[i]=k;points[i]=False;update(field,i,-1)
points=seed;field=base
for k in range(M//2,M):
    i=np.argmin(np.where(~points,field.ravel(),np.inf));rank[i]=k;points[i]=True;update(field,i,1)
assert len(set(rank.tolist()))==M
print(base64.b64encode(rank.tobytes()).decode())
