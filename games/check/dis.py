import sys
M={}
def d(s,mode):
    for t in s.split(): n,o=t.split(':'); M[int(o,16)]=(n,mode)
d('ORA:09 AND:29 EOR:49 ADC:69 LDA:A9 CMP:C9 SBC:E9 LDX:A2 LDY:A0 CPX:E0 CPY:C0','i')
d('ORA:05 AND:25 EOR:45 ADC:65 STA:85 LDA:A5 CMP:C5 SBC:E5 ASL:06 ROL:26 LSR:46 ROR:66 STX:86 LDX:A6 DEC:C6 INC:E6 BIT:24 STY:84 LDY:A4 CPY:C4 CPX:E4','z')
d('ORA:15 AND:35 EOR:55 ADC:75 STA:95 LDA:B5 CMP:D5 SBC:F5 ASL:16 ROL:36 LSR:56 ROR:76 DEC:D6 INC:F6 STY:94 LDY:B4','zx'); d('STX:96 LDX:B6','zy')
d('ORA:0D AND:2D EOR:4D ADC:6D STA:8D LDA:AD CMP:CD SBC:ED ASL:0E ROL:2E LSR:4E ROR:6E STX:8E LDX:AE DEC:CE INC:EE BIT:2C STY:8C LDY:AC CPY:CC CPX:EC JMP:4C JSR:20','a')
d('ORA:1D AND:3D EOR:5D ADC:7D STA:9D LDA:BD CMP:DD SBC:FD ASL:1E ROL:3E LSR:5E ROR:7E DEC:DE INC:FE LDY:BC','ax'); d('ORA:19 AND:39 EOR:59 ADC:79 STA:99 LDA:B9 CMP:D9 SBC:F9 LDX:BE','ay')
d('ORA:01 AND:21 EOR:41 ADC:61 STA:81 LDA:A1 CMP:C1 SBC:E1','ix'); d('ORA:11 AND:31 EOR:51 ADC:71 STA:91 LDA:B1 CMP:D1 SBC:F1','iy'); d('JMP:6C','ind')
d('BPL:10 BMI:30 BVC:50 BVS:70 BCC:90 BCS:B0 BNE:D0 BEQ:F0','r')
d('BRK:00 PHP:08 CLC:18 PLP:28 SEC:38 RTI:40 PHA:48 CLI:58 RTS:60 PLA:68 SEI:78 DEY:88 TXA:8A TYA:98 TXS:9A TAY:A8 TAX:AA CLV:B8 TSX:BA INY:C8 DEX:CA CLD:D8 INX:E8 NOP:EA SED:F8 ASLA:0A ROLA:2A LSRA:4A RORA:6A','n')
def dis(b,base,s,e):
    out=[];a=s
    while a<e:
        o=b[a-base]
        if o not in M: out.append((a,1,'.db $%02X'%o));a+=1;continue
        n,m=M[o]; g=lambda k:b[a-base+k] if a-base+k<len(b) else 0
        if m=='n': L=1;t=n
        elif m in('i','z','zx','zy','ix','iy','r'):
            L=2;v=g(1); t=n+' '+{'i':'#$%02X','z':'$%02X','zx':'$%02X,X','zy':'$%02X,Y','ix':'($%02X,X)','iy':'($%02X),Y','r':'%s'}[m]%( v if m!='r' else '$%04X'%(a+2+(v-256 if v>127 else v)))
        else:
            L=3;v=g(1)|g(2)<<8; t=n+' '+{'a':'$%04X','ax':'$%04X,X','ay':'$%04X,Y','ind':'($%04X)'}[m]%v
        out.append((a,L,t)); a+=L
    return out
if __name__=='__main__':
    # dis.py rom mapbank(prg offset) base start end
    r=open(sys.argv[1],'rb').read()[16:]; off=int(sys.argv[2],0);base=int(sys.argv[3],0);s=int(sys.argv[4],0);e=int(sys.argv[5],0)
    b=r[off:off+0x10000-base if base+0x4000>=0x10000 or len(sys.argv)<7 else off+int(sys.argv[6],0)]
    for a,L,t in dis(b,base,s,e): print('%04X  %-9s %s'%(a,' '.join('%02X'%x for x in b[a-base:a-base+L]),t))
