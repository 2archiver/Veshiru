# Eden Quick Start

Use this guide to get started using the Veshiru emulator. Veshiru is a Windows-exclusive emulator: Windows 10/11 x86-64 is supported.

**[See here](https://evilperson1337.notion.site/Eden-Quick-Start-2b057c2edaf6817b9859d8bcdb474017) for an illustrated guide.**

## Windows

### Pre-Requisites

- The [*latest C++ Redistributable*](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist?view=msvc-170#latest-supported-redistributable-version) from Microsoft.
    - Eden will not even launch without it see [*Eden Fails to Launch*](./Troubleshoot.md) for more information.
- Firmware dumped from your console
- Keys extracted from your console
- Games dumped from your console
- Internet Connection

### Steps

1. Download either the *Stable* or *Nightly* Eden application.
    <aside>
    
    ***TIP***:  If you have questions about the requirements, architectures, or general information surrounding what release you need - see the [*Basics Guide*](./Basics.md) and [*Architectures Guide*](./Architectures.md).
    
    </aside>
2. Extract the contents to wherever you want to store the program on your computer. 
    <aside>
    
    ***TIP***: If you want to run Eden completely portable (everything is stored in the folder you extracted it to) - create a folder called **user** if it is not there by default.
    
    </aside> 
3. Run ***Eden.exe*** to launch the program.  
    
    <aside>

    ***INFO***: You may get a "*Windows protected your PC"* SmartScreen message that appears.  This is just Windows Defender saying it did not recognize the application and did not run it - Eden is completely safe.  Click **More info** and then **Run anyway** to dismiss this message.
    
    </aside>
4. Eden will now launch and notify you about missing Decryption keys. Close the dialog box by hitting **OK**.
5. Navigate to **Tools > Install Decryption Keys**, navigate to the folder containing your key files and select the file, you should only be able to select one.
6. Navigate to **Tools > Install Firmware**, *Select **From Folder*** or ***From ZIP*** - depending on how your firmware is stored, navigate to where it is stored and select it. Keys are not required for this step: a firmware newer than your keys is copied into NAND and picked up once you install keys dumped from a console running that firmware or newer. The install says whether the firmware is **Switch 1** or **Switch 2** even when it cannot be read yet, and the status bar shows it (e.g. `23.0.1 (Switch 2)`) once it can. Switch 2 firmware is encrypted with Switch 2 console keys and only becomes usable with keys dumped from a Switch 2; a Switch 1 `prod.keys` cannot read it. A firmware package in decrypted form (plaintext NCAs, as converters write them) installs and runs without any keys.  
7. Double-Click the main window to add the folder containing your games.
8. Go to *Emulation > Configure > Input* and set up your controller of choice. Click **OK** to close the dialog window.
9. Double-Click a game to run it.
