// Copyright 2023 ros2_control Development Team
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "hcr_hardware/hcr_hardware.hpp"
#include <string>
#include <vector>
#include <numbers>
#include <chrono>

#ifdef _WIN32
#include <windows.h>
#include <timeapi.h>
#endif

namespace hcr_control
{

static const rclcpp::Logger LOGGER = rclcpp::get_logger("HCRSystemHardware");

CallbackReturn RobotSystem::on_init(const  hardware_interface::HardwareComponentInterfaceParams& params)
{
  if (hardware_interface::SystemInterface::on_init(params) != CallbackReturn::SUCCESS)
  {
    return CallbackReturn::ERROR;
  }

  auto info_ = params.hardware_info;

  // robot has 6 joints and 2 interfaces
  joint_position_.assign(6, 0);
  // joint_velocities_.assign(6, 0);
  joint_position_command_.assign(6, 0);
  // joint_velocities_command_.assign(6, 0);
  hw_gpio_in_.assign(8, 0);
  hw_gpio_out_.assign(8, 0);

  robot_init = false;

  for (int i = 0; i < 6; i++)
    jnts_com[i] = (double) joint_position_command_[i];

  for (const auto & joint : info_.joints)
  {
    for (const auto & interface : joint.state_interfaces)
    {
      joint_interfaces[interface.name].push_back(joint.name);
    }
  }

  // We have only 1 GPIO component configured
  if (info_.gpios.size() != 1)
  {
    RCLCPP_FATAL(
      get_logger(), "HCR has '%ld' GPIO components, '%d' expected.",
      info_.gpios.size(), 1);
    return hardware_interface::CallbackReturn::ERROR;
  }

  // 8 command interface
  if (info_.gpios[0].command_interfaces.size() != 8)
  {
    RCLCPP_FATAL(
      get_logger(), "GPIO component %s has '%ld' command interfaces, '%d' expected.",
      info_.gpios[0].name.c_str(), info_.gpios[0].command_interfaces.size(), 8);
    return hardware_interface::CallbackReturn::ERROR;
  }
  
  // 8 state interfaces
  if (info_.gpios[0].state_interfaces.size() != 8)
  {
    RCLCPP_FATAL(
      get_logger(), "GPIO component %s has '%ld' state interfaces, '%d' expected.",
      info_.gpios[0].name.c_str(), info_.gpios[1].state_interfaces.size(), 8);
    return hardware_interface::CallbackReturn::ERROR;
  }

  #ifdef _WIN32
  timeBeginPeriod(1);
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); // THREAD_PRIORITY_HIGHEST

  WSADATA wsaData;
  int result = WSAStartup(MAKEWORD(2, 2), &wsaData);
  
  if (result != 0) 
  {
    RCLCPP_FATAL(LOGGER, "WSAStartup failed with error: %d", result);
    
    return CallbackReturn::ERROR;
  }
  #endif

  const auto hcr_port = stoi(info_.hardware_parameters["hcr_port"]);
  const auto hcr_ip = info_.hardware_parameters["hcr_ip"];

  struct sockaddr_in server_addr;
  memset(&server_addr, 0, sizeof(server_addr));
  server_addr.sin_family = AF_INET;

  if (inet_pton( AF_INET, hcr_ip.c_str(),&server_addr.sin_addr) <= 0)
  {
    RCLCPP_FATAL(LOGGER, "Invalid HCR IP address %s",hcr_ip.c_str());

    return CallbackReturn::ERROR;
  }

  if (hcr_port <= 0)
  {
    RCLCPP_FATAL(LOGGER, "Invalid HCR port %d",hcr_port);

    return CallbackReturn::ERROR;
  }

  server_addr.sin_port = htons(hcr_port);

  HCR = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

  #ifdef _WIN32
  if (HCR == INVALID_SOCKET)
  #else
  if (HCR < 0)
  #endif
  {
    RCLCPP_FATAL(LOGGER, "Could not init socket");

    return CallbackReturn::ERROR;
  }

  if (bind(HCR, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0)
  {
    RCLCPP_FATAL(LOGGER, "Could not bind to HCR address");

    return CallbackReturn::ERROR;
  }
#ifdef _WIN32
  #define SOCK_OPT_CAST(ptr) reinterpret_cast<const char*>(ptr)
#else
  #define SOCK_OPT_CAST(ptr) reinterpret_cast<const void*>(ptr)
#endif
  int one = 1;
  if (setsockopt(HCR, IPPROTO_TCP, TCP_NODELAY, SOCK_OPT_CAST(&one), sizeof(one)) < 0) 
  {
    RCLCPP_FATAL(LOGGER, "setsockopt(TCP_NODELAY) failed");
  }

#ifdef TCP_QUICKACK
  one = 1;
  if (setsockopt(HCR, IPPROTO_TCP, TCP_QUICKACK, &one, sizeof(one)) < 0) 
  {
    RCLCPP_FATAL(LOGGER, "setsockopt TCP_QUICKACK) failed");
  }
#else
  RCLCPP_DEBUG(LOGGER, "TCP_QUICKACK not supported on this platform; skipping.");
#endif

  if (listen(HCR, 3) < 0)
  {
    RCLCPP_FATAL(LOGGER, "Listen failed");
    return CallbackReturn::ERROR;
  }
  RCLCPP_INFO(LOGGER, "Listening on port %d...", hcr_port);

  struct sockaddr_in socket_addr;
  int socket_addrlen = sizeof(socket_addr);
  HCR = accept(HCR, (struct sockaddr *)&socket_addr, (socklen_t *)&socket_addrlen);

#ifdef _WIN32
  if (HCR == INVALID_SOCKET) {
#else
  if (HCR < 0) {
#endif
    RCLCPP_FATAL(LOGGER, "Accept failed");
    return CallbackReturn::ERROR;
  }

  send(HCR, GET_JOINTS, strlen(GET_JOINTS), 0);

  while (robot_init == false)
  {
    std::this_thread::sleep_for(std::chrono::seconds(1));

    if (recv(HCR, HCR_buf, sizeof(HCR_buf), 0) > 0)
    {
      RCLCPP_DEBUG(LOGGER, "Get data from HCR: %s", HCR_buf);

      if (strncmp("JNT", HCR_buf, 3) == 0)
      {
        double jnts[6];
        int gpios[8];

        sscanf(HCR_buf + 4, "%lg %lg %lg %lg %lg %lg %d %d %d %d %d %d %d %d/n",
               jnts, jnts + 1, jnts + 2, jnts + 3, jnts + 4, jnts + 5,
               gpios, gpios + 1, gpios + 2, gpios + 3,
               gpios + 4, gpios + 5, gpios + 6, gpios + 7);

        for (int i = 0; i < 6; i++)
        {
          joint_position_[i] = jnts[i] * std::numbers::pi / 180.l;
        }
        
        for (int i = 0; i < 6; i++)
        {
          joint_position_command_[i] = joint_position_[i];
        }

        // for (int i = 0; i < 8; i++)
        // {
        //   hw_gpio_in_[i] = (double)gpios[i];
        // }
        
        // for (int i = 0; i < 8; i++)
        // {
        //   hw_gpio_out_[i] = hw_gpio_in_[i];
        // }

        robot_init = true;
        break;
      }
      else
      {
        RCLCPP_WARN(LOGGER, "Unknown data from HCR: %s", HCR_buf);
      }
    }
    else
    {
      RCLCPP_WARN(LOGGER, "Cant get data from HCR");
    }
  }

  RCLCPP_INFO(LOGGER, "Client connected from %s:%d", inet_ntoa(socket_addr.sin_addr), ntohs(socket_addr.sin_port));

  return CallbackReturn::SUCCESS;
}

CallbackReturn RobotSystem::on_shutdown([[maybe_unused]]const rclcpp_lifecycle::State & previous_state)
{
#ifdef _WIN32
timeEndPeriod(1);
closesocket(HCR);
WSACleanup();
#else
close(HCR);
#endif

return CallbackReturn::SUCCESS;
}

std::vector<hardware_interface::StateInterface> RobotSystem::export_state_interfaces()
{
  std::vector<hardware_interface::StateInterface> state_interfaces;

  int ind = 0;
  for (const auto & joint_name : joint_interfaces["position"])
  {
    state_interfaces.emplace_back(joint_name, "position", &joint_position_[ind++]);
  }

  hw_gpio_in_.resize(8);
  size_t ct = 0;
  for (size_t i = 0; i < info_.gpios.size(); i++)
  {
    for (auto state_if : info_.gpios.at(i).state_interfaces)
    {
      state_interfaces.emplace_back(info_.gpios.at(i).name, state_if.name, &hw_gpio_in_[ct++]);
    }
  }

  return state_interfaces;
}

std::vector<hardware_interface::CommandInterface> RobotSystem::export_command_interfaces()
{
  std::vector<hardware_interface::CommandInterface> command_interfaces;

  int ind = 0;
  for (const auto & joint_name : joint_interfaces["position"])
  {
    command_interfaces.emplace_back(joint_name, "position", &joint_position_command_[ind++]);
  }

  hw_gpio_out_.resize(8);
  size_t ct = 0;
  for (size_t i = 0; i < info_.gpios.size(); i++)
  {
    for (auto command_if : info_.gpios.at(i).command_interfaces)
    {
      command_interfaces.emplace_back(info_.gpios.at(i).name, command_if.name, &hw_gpio_out_[ct++]);
    }
  }

  return command_interfaces;
}

return_type RobotSystem::read(const rclcpp::Time & /*time*/, const rclcpp::Duration &/* period*/)
{

  if( command_sent == false )
  {
    send(HCR, GET_JOINTS, strlen(GET_JOINTS), 0);
    RCLCPP_DEBUG(LOGGER, "Send JNT command to HCR");
    command_sent = true;
  }
  
  memset(HCR_buf, '\0', sizeof(HCR_buf));

  if (recv(HCR, HCR_buf, sizeof(HCR_buf), 0) > 0)
  {
    command_sent = false;
    RCLCPP_DEBUG(LOGGER, "Get data from HCR: %s", HCR_buf);

    if (strncmp("JNT", HCR_buf, 3) == 0)
    {
      double jnts[6];
      int gpios[8];

      sscanf(HCR_buf + 4, "%lg %lg %lg %lg %lg %lg %d %d %d %d %d %d %d %d/n",
             jnts, jnts + 1, jnts + 2, jnts + 3, jnts + 4, jnts + 5,
             gpios, gpios + 1, gpios + 2, gpios + 3,
             gpios + 4, gpios + 5, gpios + 6, gpios + 7);

      for (int i = 0; i < 6; i++)
      {
        joint_position_[i] = jnts[i] * std::numbers::pi / 180.l;
      }

      for (int i = 0; i < 8; i++)
      {
        hw_gpio_in_[i] = (double) gpios[i];
      }
    }
    else
    {
      RCLCPP_WARN(LOGGER, "Unknown data from HCR: %s", HCR_buf);
    }
  }
  else
  {
    RCLCPP_WARN(LOGGER, "Cant get data from HCR");
  }

  return return_type::OK;
}

return_type RobotSystem::write(const rclcpp::Time &, const rclcpp::Duration &)
{  
  bool diff = false; 

  for (int i = 0; i < 6; i++)
  {
    if (jnts_com[i] != joint_position_command_[i])
    {
      diff = true;
      break;
    }
  }

  if (diff)
  {
    for (int i = 0; i < 6; i++)
      jnts_com[i] = (double) joint_position_command_[i];

    memset(HCR_buf, '\0', sizeof(HCR_buf));

    sprintf(HCR_buf, "MOV %7.2f %7.2f %7.2f %7.2f %7.2f %7.2f\n",
            (float)(jnts_com[0] * 180.l / std::numbers::pi),
            (float)(jnts_com[1] * 180.l / std::numbers::pi),
            (float)(jnts_com[2] * 180.l / std::numbers::pi),
            (float)(jnts_com[3] * 180.l / std::numbers::pi),
            (float)(jnts_com[4] * 180.l / std::numbers::pi),
            (float)(jnts_com[5] * 180.l / std::numbers::pi));

    send(HCR, HCR_buf, strlen(HCR_buf), 0);
    command_sent = true;

    RCLCPP_DEBUG(LOGGER, "Send command to HCR: %s", HCR_buf);
    return return_type::OK;
  }

  diff = false;

  for (int i = 0; i < 8; i++)
  {
    if (gpo_com[i] != hw_gpio_out_[i])
    {
      diff = true;
      break;
    }
  }

  if (diff)
  {
    for (int i = 0; i < 8; i++)
      gpo_com[i] = (double) hw_gpio_out_[i];

    memset(HCR_buf, '\0', sizeof(HCR_buf));

    sprintf(HCR_buf, "GPO %d %d %d %d %d %d %d %d\n",
            (int)gpo_com[0], (int)gpo_com[1], (int)gpo_com[2], (int)gpo_com[3],
            (int)gpo_com[4], (int)gpo_com[5], (int)gpo_com[6], (int)gpo_com[7]);

    send(HCR, HCR_buf, strlen(HCR_buf), 0);

    RCLCPP_INFO(LOGGER, "Send command to HCR: %s", HCR_buf);
    return return_type::OK;
  }

  send(HCR, GET_JOINTS, strlen(GET_JOINTS), 0);
  RCLCPP_DEBUG(LOGGER, "Send JNT command to HCR");
  command_sent = true;
  return return_type::OK;
}

}  // namespace hcr_control

#include "pluginlib/class_list_macros.hpp"

PLUGINLIB_EXPORT_CLASS(
  hcr_control::RobotSystem, hardware_interface::SystemInterface)
