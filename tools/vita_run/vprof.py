# Junta los perfiles de la Vita (run.txt) de todos los tramos de combate: media de ms por fotograma
import re,sys,collections
own=collections.Counter(); inc=collections.Counter(); n=0; cur=None
for l in open(sys.argv[1],encoding='utf-8',errors='replace'):
    m=re.search(r'partida: ([\d.]+) pasos',l)
    if l.startswith('medidor:'):
        cur = m and float(m.group(1))>40 and 'IA:' in l
        if cur: n+=1
        continue
    if not cur: continue
    m=re.match(r'\s+([\d.]+) ms\s+(\S+?):\d+\s',l)
    if m: own[m.group(2)]+=float(m.group(1)); continue
    m=re.match(r'\s+con todo:\s+([\d.]+) ms (\S+)',l)
    if m: inc[m.group(2)]+=float(m.group(1))
print('tramos',n)
print('-- propio (incluye integradas que llama)')
for k,v in own.most_common(25): print('%6.2f %s'%(v/n,k))
print('-- con todo')
for k,v in inc.most_common(25): print('%6.2f %s'%(v/n,k))
