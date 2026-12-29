"""Make mono effect stems and process the separate, original Sound masters, when provided."""
from pathlib import Path
import math
import subprocess
import sys
import numpy as np

output = Path(__file__).resolve().parents[1] / "sounds"
rate = 32000
rng = np.random.default_rng(1971)


def encode(name, args, data=None):
    subprocess.run(["ffmpeg","-v","error","-y",*args,"-map_metadata","-1","-fflags","+bitexact",
                    "-flags:a","+bitexact","-c:a","libvorbis","-q:a","4",str(output/(name+".ogg"))], input=data, check=True)


def sound(name, signal, peak=.74):
    samples = (signal / np.max(np.abs(signal)) * peak * 32767).astype("<i2")
    encode(name,["-f","s16le","-ar",str(rate),"-ac","1","-i","-"],samples.tobytes())


def noise(t, low, high):
    f = np.fft.rfftfreq(len(t), 1/rate)
    envelope = np.exp(-(f/high)**2) * (1-np.exp(-(f/low)**2))
    n = np.fft.irfft(np.fft.rfft(rng.normal(size=len(t))) * envelope)
    return n / np.std(n)


def seconds(n):
    return np.arange(int(n*rate))/rate


def click(t, start, decay):
    x = np.maximum(0,t-start)
    return np.minimum(x*1300,1)*np.exp(-decay*x)


def effects():
    t = seconds(9)
    swell = 1+.17*np.sin(math.tau*t/9)+.15*np.sin(math.tau*t/3)
    sound("rain",noise(t,240,8500)*swell+noise(t,4000,7600)*rng.random(len(t))*.55)
    sound("river",noise(t,55,520)*swell+.32*noise(t,560,3200)*(1+np.cos(t*math.tau*8/9)))
    sound("wind",noise(t,65,240)*swell+.13*noise(t,500,1300))
    sound("insects",np.sin(math.tau*3600*t)*(np.maximum(0,np.sin(6*math.tau*t))**4)*swell+.1*noise(t,3000,6000))
    sound("thunder",noise(t,21,98)*(click(t,.1,1.9)+.38*click(t,.55,1.2)+.32*click(t,1.1,.8)))
    t = seconds(1.48)
    shot = noise(t,60,130)*click(t,.014,16)+noise(t,120,6700)*click(t,.011,51)
    for lag,gain in ((.079,.22),(.14,.13),(.23,.079)):
        shot += gain*np.roll(shot,int(rate*lag))
    sound("report",shot+.15*noise(t,120,760)*click(t,.046,4.7),.97)
    sound("action",noise(t,1100,4800)*(click(t,.07,64)+.6*click(t,.51,22)+click(t,1,37)))
    sound("boat",np.sin(math.tau*(130+16*np.sin(18*t))*t)*click(t,.12,4)+noise(t,100,800)*click(t,.2,6))
    t = seconds(.49)
    for name,band,loudness in [("mud",1900,.53),("step",3900,.44),("wood",530,.52),("splash",6900,.68)]:
        sound(name,noise(t,45,144)*click(t,.032,25)+.38*noise(t,112,band)*click(t,.055,12),loudness)
    sound("cloth",noise(t,600,4160)*np.sin(math.pi*t/.49)**4,.33)
    sound("hit",noise(t,34,144)*click(t,.02,20)+.13*noise(t,1000,3100)*click(t,.01,43))
    sound("select",np.sin(2*math.pi*416*t)*click(t,.01,44),.27)


def masters(theme, rafiq, amina):
    encode("crossing",["-i",theme,"-af","afade=t=out:st=43:d=4"])
    for name, path, gain in (("rafiq",rafiq,4),("amina",amina,9)):
        for i in range(6):
            encode(name+str(i+1),["-ss",str(8*i),"-i",path,"-t","8","-ac","1","-af",
                                   f"volume={gain}dB,afade=t=in:d=0.024,afade=t=out:st=7.8:d=0.19"])


if __name__ == "__main__":
    effects()
    if len(sys.argv)>1:
        masters(*sys.argv[1:])
