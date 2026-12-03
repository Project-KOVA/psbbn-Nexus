#!/usr/bin/perl
# SPDX-License-Identifier: MIT
# An explicit scan only. Compatible with the image's Perl 5.005.
use strict;
use Fcntl qw(O_RDONLY O_RDWR O_WRONLY O_CREAT O_EXCL O_NONBLOCK LOCK_EX LOCK_NB);

my $library = '/opt0/bn/nexus/library';
my $sqlite = '/opt1/database/sqlite';
my $fsync_nr = 4118; # Verified in the PS2 kernel's asm-mips/unistd.h.
my $history = "Nexus MMCE v12 refresh pid=$$ uid=$< euid=$>\n";
my @logs = ("$library/refresh-last.log", "/tmp/nexus-mmce-refresh.log");

sub sync_handle { return syscall($fsync_nr, fileno($_[0])) == 0; }

sub checkpoint {
    my ($message) = @_;
    $history .= "$message\n";
    # Keep the preallocated receipt's blocks and directory entry in place.
    my $text = length($history) > 8180
        ? substr($history,0,2048)."\n[...]\n".substr($history,-6100) : $history;
    $text .= "\n-- end --\n";
    $text .= ' ' x (8192-length($text));
    foreach my $file (@logs) {
        next unless sysopen(LOGFILE, $file, O_WRONLY|O_CREAT, 0600);
        my $offset = 0;
        while ($offset < length($text)) {
            my $n = syswrite(LOGFILE, $text, length($text)-$offset, $offset);
            last unless defined($n) && $n > 0;
            $offset += $n;
        }
        sync_handle(\*LOGFILE);
        close(LOGFILE);
    }
}

sub proc_text {
    my ($path) = @_;
    return "$path: $!\n" unless open(PROCFILE, "<$path");
    my $text = '';
    while (<PROCFILE>) {
        next if $path eq '/proc/mounts' && !m! /(?:opt0|opt1)? !;
        $text .= $_;
        last if length($text) >= 1000;
    }
    close(PROCFILE);
    return $text;
}

sub failed {
    my ($operation) = @_;
    my ($errno, $reason) = (0+$!, "$!");
    die "$operation errno=$errno ($reason)\n";
}

sub kernel_errors {
    return '' unless open(KERNEL, '/bin/dmesg |');
    my @lines;
    while (<KERNEL>) {
        next unless /(?:mmce|hda|ext2|buffer I\/O|end_request|out of memory|killed process)/i;
        push @lines, $_;
        shift @lines if @lines > 8;
    }
    close(KERNEL);
    return join('', @lines);
}

# Exercise create, file sync, rename, parent sync and reopen with the same
# effective credentials and on the same filesystems as the catalog worker.
# Reserve both names exclusively. Only our own test files are removed.
sub write_test {
    my ($dir) = @_;
    my ($a, $b) = ("$dir/.nx-write-$$.tmp", "$dir/.nx-write-$$.done");
    my ($own_a, $own_b) = (0, 0);
    my $data = "NX12 $$\n";
    my $ok = eval {
        sysopen(PARENT, $dir, O_RDONLY) or failed('open directory');
        sysopen(FILE_A, $a, O_WRONLY|O_CREAT|O_EXCL, 0600) or failed('create scratch file');
        $own_a = 1;
        syswrite(FILE_A, $data, length($data)) == length($data) or failed('write');
        sync_handle(\*FILE_A) or failed('fsync file');
        close(FILE_A) or failed('close file');
        sysopen(FILE_B, $b, O_WRONLY|O_CREAT|O_EXCL, 0600) or failed('reserve rename target');
        $own_b = 1;
        close(FILE_B) or failed('close rename target');
        rename($a, $b) or failed('rename');
        $own_a = 0;
        sync_handle(\*PARENT) or failed('fsync directory');
        sysopen(VERIFY, $b, O_RDONLY) or failed('reopen');
        my $readback = '';
        sysread(VERIFY, $readback, length($data)) == length($data) && $readback eq $data
            or die "readback mismatch or short read\n";
        close(VERIFY) or failed('close readback');
        1;
    };
    my $error = $@;
    foreach my $handle (\*FILE_A, \*FILE_B, \*VERIFY) {
        close($handle) if defined(fileno($handle));
    }
    if ($own_a && !unlink($a)) { $error .= "unlink scratch: $!\n"; }
    if ($own_b && !unlink($b)) { $error .= "unlink renamed scratch: $!\n"; }
    if (defined(fileno(PARENT))) {
        if (($own_a || $own_b) && !sync_handle(\*PARENT)) { $error .= "fsync cleanup: $!\n"; }
        close(PARENT);
    }
    return $error if length($error);
    return $ok ? '' : "write test interrupted\n";
}

sub worker_result {
    my $pid = open(WORKER, '-|');
    return (19, "fork: $!") unless defined($pid);
    if (!$pid) {
        open(STDERR, '>&STDOUT') or exit 126;
        exec("$library/worker", 'refresh-card');
        print STDERR "exec worker: $!\n";
        exit 127;
    }
    my $output = '';
    while (<WORKER>) { $output .= $_ if length($output) < 2048; }
    close(WORKER);
    my $wait = $?;
    my $detail = "worker wait=$wait\n$output";
    return (19, $detail) if $wait == -1 || ($wait & 127) || ($wait >> 8) >= 126;
    if ($wait == 0) {
        return (2, $detail) if $output =~ /"refreshed":true,[^\n]*"rows":0\}/;
        return (0, $detail) if $output =~ /"refreshed":true,[^\n]*"rows":[1-9]\d*\}/;
    }
    return (3, $detail) if $output =~ /explicit source enumeration/;
    return (20, $detail) if $output =~ /database open/;
    return (21, $detail) if $output =~ /stopped at publication/;
    return (23, $detail) if $output =~ /saved catalog|catalog encoding|retired catalog identities/;
    return (24, $detail);
}

checkpoint("entered explicit refresh\n".proc_text('/proc/mounts').proc_text('/proc/psbbn_mmce'));
if (-e '/opt0/bn/nexus/vmc/card-create.txn') { checkpoint('virtual card operation active'); exit 5; }
checkpoint('checking catalog directory write');
my $catalog_error = write_test($library);
checkpoint('catalog directory: '.($catalog_error || 'passed')."\nchecking Game Collection directory write");
my $collection_error = write_test($sqlite);
checkpoint('Game Collection directory: '.($collection_error || 'passed'));
if ($catalog_error || $collection_error) {
    checkpoint(proc_text('/proc/psbbn_mmce').kernel_errors());
    exit($catalog_error ? 17 : 18);
}
my $precondition = eval {
    sysopen(LOCKFILE, "$library/lock", O_RDWR|O_CREAT|O_NONBLOCK, 0600) or failed('open library lock');
    flock(LOCKFILE, LOCK_EX|LOCK_NB) or failed('flock library lock');
    close(LOCKFILE);
    sysopen(CAPS, "$library/capabilities", O_RDONLY) or failed('open capabilities');
    close(CAPS);
    sysopen(DEVICE, '/dev/hda', O_RDONLY|O_NONBLOCK) or failed('open MMCE device');
    close(DEVICE);
    1;
};
if (!$precondition) { checkpoint($@); exit 22; }
checkpoint('starting game discovery worker');
my ($code, $detail) = worker_result();
checkpoint("$detail\nresult=$code\n".proc_text('/proc/psbbn_mmce'));
checkpoint(kernel_errors()) if $code != 0 && $code != 2;
if (($code == 0 || $code == 2) && proc_text('/proc/partitions') =~ /^\s*22\s+0\s/m) {
    system("$library/worker", 'refresh') == 0 && system("$library/ps1/worker", 'refresh') == 0
        && system('/opt0/bn/nexus/refresh-jackets');
}
exit $code;
