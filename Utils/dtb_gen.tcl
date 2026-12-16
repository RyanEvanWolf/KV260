# Check if an argument was provided
if {[llength $argv] == 0} {
    puts "Error: Please provide the path to the XSA file."
    puts "Usage: xsct dtb_gen.tcl <path/to/file.xsa>"
    exit 1
}

set xsa_path [lindex $argv 0]
set XSA [file tail $xsa_path]
set Name [file rootname $XSA]
set DEV_TREE_XILINX /home/ryan/KV260/system-device-tree-xlnx

set WorkspaceDir "${Name}_ws"

puts "XSA File: $XSA"
puts "Workspace Directory: $WorkspaceDir"

# 1. Create workspace directory if it doesn't exist
if {![file exists $WorkspaceDir]} {
    file mkdir $WorkspaceDir
    puts "Created workspace directory: $WorkspaceDir"
}

# Copy the XSA file directly into the workspace folder
file copy -force $xsa_path $WorkspaceDir/

# Change into the workspace directory
cd $WorkspaceDir

# 2. Clean sdt_output if it already exists from a previous run
if {[file exists "sdt_output"]} {
    file delete -force "sdt_output"
    puts "Cleaned existing sdt_output directory."
}

# 3. Generate Device Tree using sdtgen in the workspace root
sdtgen set_dt_param -dir sdt_output -xsa $XSA -repo $DEV_TREE_XILINX
sdtgen set_dt_param -board_dts zynqmp-sm-k26-reva
sdtgen generate_sdt

# 4. Create the project subfolder ($Name) for shell.json
if {![file exists $Name]} {
    file mkdir $Name
    puts "Created subfolder: $Name"
}

# 5. Create shell.json inside the $Name subfolder
set json_file [open "$Name/shell.json" w]
puts $json_file "{\n    \"shell_type\": \"XRT_FLAT\",\n    \"num_slots\": \"1\"\n}"
close $json_file

puts "Successfully generated structure inside $WorkspaceDir/"