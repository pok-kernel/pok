--                               POK header
--
-- The following file is a part of the POK project. Any modification should
-- be made according to the POK licence. You CANNOT use this file or a part
-- of a file for your own project.
--
-- For more information on the POK licence, please see our LICENCE FILE
--
-- Please follow the coding guidelines described in doc/CODING_GUIDELINES
--
--                                      Copyright (c) 2007-2025 POK team

with Ada.Unchecked_Conversion;
with APEX; use APEX;
with APEX.Health_Monitoring; use APEX.Health_Monitoring;
with APEX.Partitions; use APEX.Partitions;
with APEX.Processes;
with APEX.Sampling_Ports; use APEX.Sampling_Ports;
with APEX.Timing; use APEX.Timing;
with System.Storage_Elements; use System.Storage_Elements;

package body Probe is
   use type Interfaces.C.int;
   function Process_Id_Value is new Ada.Unchecked_Conversion
     (APEX.Processes.Process_Id_Type, Interfaces.C.int);

   function Run return Interfaces.C.int is
      RC : Return_Code_Type;
      Clock : System_Time_Type;
      Part : Partition_Status_Type;
      Fault : Error_Status_Type;
      Port : Sampling_Port_Id_Type;
      Status : Sampling_Port_Status_Type;
      Name : Sampling_Port_Name_Type := (1 => 'X', 30 => 'Z', others => ' ');
   begin
      Get_Time (Clock, RC);
      if RC /= No_Error or else Clock /= 16#1122334455667788# then
         return 1;
      end if;
      Get_Partition_Status (Part, RC);
      if RC /= No_Error or else Part.Period /= 11 or else Part.Duration /= 12
        or else Part.Lock_Level /= 14 or else Part.Operating_Mode /= Normal
        or else Part.Start_Condition /= Hm_Partition_Restart
        or else Part.Num_Assigned_Cores /= 3
      then
         return 2;
      end if;
      Get_Error_Status (Fault, RC);
      if RC /= No_Error or else Fault.Error_Code /= Memory_Violation
        or else Process_Id_Value (Fault.Failed_Process_Id) /= 17
        or else Fault.Length /= 1 or else To_Integer (Fault.Failed_Address) /= 16#1234#
        or else Fault.Message (0) /= 42 or else Fault.Message (127) /= 24
      then
         return 3;
      end if;
      Create_Sampling_Port (Name, 4, Destination, 37, Port, RC);
      if RC /= No_Error then
         return 4;
      end if;
      Get_Sampling_Port_Status (Port, Status, RC);
      if RC /= No_Error or else Status.Refresh_Period /= 37
        or else Status.Max_Message_Size /= 4 or else Status.Port_Direction /= Destination
        or else Status.Last_Msg_Validity /= Valid
      then
         return 5;
      end if;
      return 0;
   end Run;
end Probe;
