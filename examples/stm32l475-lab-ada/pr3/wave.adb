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
--                                      Copyright (c) 2007-2026 POK team

-- Copyright (c) 2026 POK team
with Interfaces; use Interfaces;
with System; use System;
with System.Machine_Code;

package body Wave is
   subtype Port_ID is Integer_32;
   -- ARM EABI represents the C APEX return-code enum as one byte.
   subtype Return_Code is Unsigned_8;
   subtype Nanoseconds is Integer_64;
   OK : constant Return_Code := 0;
   No_Action : constant Return_Code := 1;
   Source : constant Integer_32 := 0;

   procedure Create_Sampling_Port
     (Name : Address; Size, Direction : Integer_32; Refresh : Nanoseconds;
      Port : out Port_ID; Result : out Return_Code)
     with Import, Convention => C, External_Name => "CREATE_SAMPLING_PORT";
   procedure Write_Sampling_Message
     (Port : Port_ID; Data : Address; Size : Integer_32; Result : out Return_Code)
     with Import, Convention => C, External_Name => "WRITE_SAMPLING_MESSAGE";
   procedure Get_Time (Now : out Nanoseconds; Result : out Return_Code)
     with Import, Convention => C, External_Name => "GET_TIME";

   procedure Idle is
   begin
      System.Machine_Code.Asm ("wfi", Volatile => True);
   end Idle;

   Fault : Return_Code with Volatile;
   procedure Fail (Result : Return_Code) with No_Return;
   procedure Fail (Result : Return_Code) is
   begin
      Fault := Result;
      loop
         Idle;
      end loop;
   end Fail;

   -- The light runtime reports a failed check here; there is no unwinder.
   procedure Last_Chance (Location : Address; Line : Integer)
     with Export, Convention => C,
          External_Name => "__gnat_last_chance_handler", No_Return;
   procedure Last_Chance (Location : Address; Line : Integer) is
      pragma Unreferenced (Location, Line);
   begin
      Fail (Return_Code'Last);
   end Last_Chance;

   procedure Run is
      Name : aliased constant String := "wave_out" & ASCII.NUL;
      Step : constant Nanoseconds := 64_000_000;
      Published : Nanoseconds := 0;
      Started : Boolean := False;
      Now : Nanoseconds;
      Result : Return_Code;
      Port : Port_ID;
      Phase : aliased Unsigned_8;
   begin
      Create_Sampling_Port (Name'Address, 1, Source, 250_000_000, Port, Result);
      if Result /= OK and Result /= No_Action then
         Fail (Result);
      end if;
      loop
         Get_Time (Now, Result);
         if Result /= OK then
            Fail (Result);
         end if;
         if not Started or else Now - Published >= Step then
            Phase := Unsigned_8 ((Now / Step) mod 32);
            Write_Sampling_Message (Port, Phase'Address, 1, Result);
            if Result /= OK then
               Fail (Result);
            end if;
            Published := Now;
            Started := True;
         end if;
         Idle;
      end loop;
   end Run;
end Wave;
