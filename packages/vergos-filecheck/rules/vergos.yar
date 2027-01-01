// The standard harmless file for checking that a scanner is awake.
rule Test_file_EICAR
{
    meta:
        author = "VERGOS"
        description = "The EICAR test file. It is harmless."
    strings:
        $a = "$EICAR-STANDARD-ANTIVIRUS-TEST-FILE!"
    condition:
        filesize < 4096 and $a
}
