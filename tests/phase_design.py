"""Offline minimax approximation for the symmetric odd branch of a half-band FIR."""
import math


def solve(rows):
    for i in range(len(rows)):
        pivot=max(range(i,len(rows)),key=lambda j:abs(rows[j][i]))
        rows[i],rows[pivot]=rows[pivot],rows[i]
        v=rows[i][i]
        rows[i]=[x/v for x in rows[i]]
        for j,r in enumerate(rows):
            if j!=i:
                rows[j]=[x-r[i]*y for x,y in zip(r,rows[i])]
    return [r[-1] for r in rows]


def taps(k,f):
    # On a 2x stage the image band is the mirror of the passband.
    grid=4096
    basis=[[2*math.cos((2*i+1)*math.pi*f*j/grid) for i in range(k)] for j in range(grid+1)]
    active=[round(grid*j/k) for j in range(k+1)]
    for _ in range(40):
        weights=solve([basis[idx]+[(-1)**j,1] for j,idx in enumerate(active)])[:-1]
        errors=[sum(a*b for a,b in zip(row,weights))-1 for row in basis]
        peaks=[0]+[j for j in range(1,grid) if (errors[j]-errors[j-1])*(errors[j]-errors[j+1])>0]+[grid]
        if len(peaks)!=k+1:
            raise ValueError(f"review exchange for {k} {f} {len(peaks)}")
        if peaks==active or max(map(abs,errors))-min(abs(errors[i]) for i in active)<1e-12:
            return [x/(2*sum(weights)) for x in weights]
        active=peaks
    raise ValueError("unconverged")
