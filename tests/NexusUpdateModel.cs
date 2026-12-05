// SPDX-License-Identifier: MIT
using System;
using System.IO;
using System.Collections.Generic;
public sealed class NexusUpdateModel : Stream {
    readonly Stream baseline;
    readonly Stream games; readonly long gameOffset;
    public readonly Dictionary<long,byte[]> Blocks=new Dictionary<long,byte[]>();
    public int Writes,FailWrite=-1;
    public NexusUpdateModel(Stream baseline){this.baseline=baseline;}
    public NexusUpdateModel(Stream baseline, Stream games, long gameOffset) : this(baseline) {this.games=games;this.gameOffset=gameOffset;}
    public override bool CanRead{get{return true;}} public override bool CanWrite{get{return true;}} public override bool CanSeek{get{return true;}}
    public override long Length{get{return 500000000000L;}} public override long Position{get;set;}
    public override long Seek(long n,SeekOrigin origin){Position=origin==SeekOrigin.Begin?n:origin==SeekOrigin.Current?Position+n:Length+n;return Position;}
    public override void SetLength(long n){throw new NotSupportedException();} public override void Flush(){}
    public override int Read(byte[] buffer,int offset,int count){
        if(Position%512!=0||count%512!=0)throw new IOException("Raw read is not sector aligned.");
        count=(int)Math.Min(count,Length-Position);int done=0;
        while(done<count){long start=Position/4096*4096;int at=(int)(Position-start),n=Math.Min(count-done,4096-at);byte[] data;
            if(Blocks.TryGetValue(start,out data))Array.Copy(data,at,buffer,offset+done,n);
            else if(Position<baseline.Length){baseline.Position=Position;int got=baseline.Read(buffer,offset+done,n);if(got!=n)throw new EndOfStreamException();}
            else if(games!=null && Position>=gameOffset && Position<games.Length){games.Position=Position;if(games.Read(buffer,offset+done,n)!=n)throw new EndOfStreamException();}
            else Array.Clear(buffer,offset+done,n);
            Position+=n;done+=n;
        }return count;
    }
    public override void Write(byte[] data,int offset,int count){
        if(Position%4096!=0||count!=4096)throw new IOException("Unaligned write.");
        if(++Writes==FailWrite){byte[] partial=new byte[4096];long before=Position;Read(partial,0,4096);Position=before;Array.Copy(data,offset,partial,0,1536);Blocks[before]=partial;throw new IOException("Injected partial write failure.");}
        byte[] copy=new byte[4096];Array.Copy(data,offset,copy,0,4096);Blocks[Position]=copy;Position+=count;
    }
    public void Export(long at,long bytes,string path){using(var output=File.Create(path)){byte[] data=new byte[1048576];Position=at;while(bytes>0){int n=Read(data,0,(int)Math.Min(bytes,data.Length));bool any=false;for(int i=0;i<n;i++)if(data[i]!=0){any=true;break;}if(any)output.Write(data,0,n);else output.Position+=n;bytes-=n;}output.SetLength(output.Position);}}
}
