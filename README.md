# PLUGCRYPT
### PlugCrypt uses a USB flash drive as a physical key to lock and unlock selected folders on Linux. 

# HOW TO RUN

## Step 1: Install Libraries 
#### Make sure that you are currently in the project folder. 
``` 
cd /path/USB-ACCESS-KEY-DRIVER 
```
#### Install the proper libraries.

```
sudo apt update
sudo apt install build-essential pkg-config libgtk-4-dev libudev-dev libsqlite3-dev kmod procps util-linux
sudo apt install "linux-headers-$(uname -r)"
```

#### If Kali amd64 can’t find headers for the running kernel, run these commands:
```
sudo apt install linux-image-amd64 linux-headers-amd64
sudo reboot
```

## STEP 2: Start the Program 
#### To start the program, run this command:
```
bash gui.sh
```
## NOTE: If this command errors in the VScode terminal, you will have to run this command in your OS's terminal (UBUNTU/KALI)

This should start the front end and allow you to select the folders you would like to lock as well as the drive you want to use as the key.