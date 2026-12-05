using System;
using System.IO;

// Reconstruct the released Movie dashboard and launcher on the v21 hardware layout.
// The outer NexusUpdateModel records every write in memory.
public sealed class NexusMixedMovieBaseline : Stream {
    readonly Stream original, movie;
    public NexusMixedMovieBaseline(Stream original, Stream movie) { this.original = original; this.movie = movie; }
    public override long Position { get; set; }
    public override long Length { get { return original.Length; } }
    public override bool CanRead { get { return true; } }
    public override bool CanSeek { get { return true; } }
    public override bool CanWrite { get { return false; } }
    public override long Seek(long offset, SeekOrigin origin) {
        Position = (origin == SeekOrigin.Begin ? 0 : origin == SeekOrigin.Current ? Position : Length) + offset;
        return Position;
    }
    public override int Read(byte[] buffer,int offset,int count) {
        long[] boundaries = {4299161600L, 4299161600L+532676608L, 4836032512L, 4836032512L+532676608L, Length};
        int copied=0;
        while (copied<count && Position<Length) {
            int region=Array.FindIndex(boundaries,b => b>Position);
            Stream file = region==1 || region==3 ? movie : original;
            file.Position=Position;
            int n=file.Read(buffer,offset+copied,(int)Math.Min(count-copied,boundaries[region]-Position));
            if (n==0) throw new EndOfStreamException();
            Position+=n; copied+=n;
        }
        return copied;
    }
    public override void Flush() {}
    public override void SetLength(long value) { throw new NotSupportedException(); }
    public override void Write(byte[] buffer,int offset,int count) { throw new NotSupportedException(); }
}
